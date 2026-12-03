//! Independent check of a losing search: build a *safe set* of states from which the
//! Algorithm survives forever on boards of at most `max_size` segments.
//!
//! A set `S` of (normalised) states is safe when it contains the start state and every
//! `s` in `S` satisfies:
//! 1. no insert move of `s` leaves the Algorithm without an allowed colour,
//! 2. for every insert move of `s`, some allowed colour leads to a state in `S`,
//! 3. every reduction of `s` is in `S`.
//!
//! At `size(s) ≥ max_size` there are no insert moves, so only rule 3 applies. Such states
//! are not kept in the visited set: when a colour outcome is at the size limit, its
//! reductions are added instead, which is all rule 3 asks of it. The Algorithm makes no
//! choice there, so the visited set (states below the limit) holds all its decisions.
//!
//! The map only guides which colour to pick (`marked_win`): every visited state is checked
//! against the three rules, so a wrong map entry can make the check fail, never pass
//! falsely.
//!
//! The safe set with the colour picked for each insert move is a strategy for the
//! Algorithm. `algorithm_strategy` writes it out (format in `write_algorithm_strategy`).

use dashmap::DashSet;
use rayon::prelude::*;
use smallvec::SmallVec;
use std::{
    fmt::Write as _,
    hash::Hash,
    io::Write,
    sync::{
        atomic::{AtomicU64, Ordering::Relaxed},
        mpsc, Mutex,
    },
    time::{Duration, Instant},
};

use super::search_state::{FindStatus, SearchState};
use crate::{
    moves::Move,
    memory::{self, format_bytes},
    state::{compressed::CompressedState, State},
};

/// Visited states per size; sizes are at most 14 (28 events).
type SizeCounts = [usize; 16];

#[derive(Debug)]
pub enum Verification<const MAX_CLIQUE: u32> {
    /// A safe set was found. `by_size[k]`: its states with `k` segments (below the limit).
    Verified { by_size: SizeCounts },
    Failed {
        state: State<MAX_CLIQUE>,
        /// The insert move that broke a rule, if the failure was at an insert move.
        move_: Option<Move>,
        reason: &'static str,
        /// States visited before the failure was found.
        visited: usize,
    },
}

impl<const MAX_CLIQUE: u32> Verification<MAX_CLIQUE> {
    pub fn is_verified(&self) -> bool {
        matches!(self, Verification::Verified { .. })
    }
    pub fn visited(&self) -> usize {
        match self {
            Verification::Verified { by_size } => by_size.iter().sum(),
            Verification::Failed { visited, .. } => *visited,
        }
    }
    /// Visited states per size, up to the largest non-empty size (only when verified).
    pub fn by_size(&self) -> Option<&[usize]> {
        match self {
            Verification::Verified { by_size } => {
                let len = by_size.iter().rposition(|&n| n > 0).map_or(0, |i| i + 1);
                Some(&by_size[..len])
            }
            Verification::Failed { .. } => None,
        }
    }
}

impl<const MAX_CLIQUE: u32> std::fmt::Display for Verification<MAX_CLIQUE> {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Verification::Verified { .. } => {
                write!(f, "verified (safe set of {} states below the size limit", self.visited())?;
                let sizes = self.by_size().unwrap_or_default();
                let sizes: Vec<_> = sizes.iter().enumerate().map(|(k, n)| format!("{k}:{n}")).collect();
                write!(f, "; by size {})", sizes.join(" "))
            }
            Verification::Failed { state, move_, reason, visited } => {
                write!(f, "FAILED at state {state}")?;
                if let Some(Move(start, end)) = move_ {
                    write!(f, ", move {start} {end}")?;
                }
                write!(f, ": {reason} (after {visited} states)")
            }
        }
    }
}

/// Current (Linux) or peak (macOS) RSS, for the log.
fn memory_column() -> String {
    memory::current().best_rss().map_or("-".into(), format_bytes)
}

struct Failure<const MAX_CLIQUE: u32> {
    state: State<MAX_CLIQUE>,
    move_: Option<Move>,
    reason: &'static str,
}

/// Key of a normalised state, limits included, in the visited set. Must be injective on
/// the states that are stored: those below the size limit.
trait VisitKey: Copy + Eq + Hash + Send + Sync {
    fn of<const MAX_CLIQUE: u32>(state: &State<MAX_CLIQUE>) -> Self;
}

impl VisitKey for u128 {
    fn of<const MAX_CLIQUE: u32>(state: &State<MAX_CLIQUE>) -> Self {
        state.data
    }
}

/// Compressed events (`5·size − 4` bits, from the top) and the two 5-bit limits (the low
/// 10 bits). The events end with an end code (a 1 bit), which fixes their length. Fits
/// for `size ≤ 11`, so for every state below a size limit of at most 12.
impl VisitKey for u64 {
    fn of<const MAX_CLIQUE: u32>(state: &State<MAX_CLIQUE>) -> Self {
        debug_assert!(state.size() <= MAX_U64_KEY_SIZE, "state too large for a u64 key");
        let events = CompressedState::<8>::new(*state).to_u64();
        events | (state.limit_front() as u64) << 5 | state.limit_back() as u64
    }
}

/// The largest state size whose `u64` key leaves the low 10 bits free: `5·11 − 4 = 51`.
const MAX_U64_KEY_SIZE: u8 = 11;

/// Normalised copy of a state.
fn normalized<const MAX_CLIQUE: u32>(state: State<MAX_CLIQUE>) -> State<MAX_CLIQUE> {
    let mut state = state;
    state.normalize();
    state
}

/// Both reductions of a state (those that exist), normalised.
fn reductions<const MAX_CLIQUE: u32>(
    state: &State<MAX_CLIQUE>,
) -> impl Iterator<Item = State<MAX_CLIQUE>> {
    [state.try_moved_limit_front(), state.try_moved_limit_back()]
        .into_iter()
        .flatten()
        .map(normalized)
}

impl<const MAX_CLIQUE: u32> SearchState<MAX_CLIQUE> {
    fn status(&self, state: &State<MAX_CLIQUE>) -> FindStatus {
        self.get_knowledge(state).status
    }

    /// The map says Builder wins from the normalised `state`: a stored `Winning` entry
    /// applies to it or, recursively, to one of its reductions (wins at the size limit are
    /// often stored only for the reductions). The recursion stops at states stored as
    /// losing: their reductions were checked when the search evaluated them. Follows
    /// reductions only, so it ends within `size` levels.
    fn marked_win(&self, state: State<MAX_CLIQUE>) -> bool {
        let mut stack: SmallVec<[State<MAX_CLIQUE>; 32]> = SmallVec::new();
        let mut seen: SmallVec<[u128; 64]> = SmallVec::new();
        stack.push(state);
        while let Some(s) = stack.pop() {
            if seen.contains(&s.data) {
                continue;
            }
            seen.push(s.data);
            match self.status(&s) {
                FindStatus::Winning(_) => return true,
                FindStatus::Losing { .. } => {}
                FindStatus::InProgress | FindStatus::Unknown => stack.extend(reductions(&s)),
            }
        }
        false
    }
}

/// A colour outcome chosen for the safe set: the state itself or, at the size limit, its
/// reductions.
type Targets<const MAX_CLIQUE: u32> = SmallVec<[State<MAX_CLIQUE>; 2]>;

/// Preference among the colour outcomes of a move (lower is better).
type Rank = (u8, u8);
const IN_SAFE_SET: Rank = (0, 0);
const UNKNOWN: Rank = (2, 0);
fn found_losing(depth: u8) -> Rank {
    (1, u8::MAX - depth)
}

/// Where the Algorithm strategy goes, if it is written. Threads format lines into their own
/// buffers and take the lock only to hand over a full buffer.
type Output<'a> = Option<Mutex<&'a mut (dyn Write + Send)>>;

/// A thread's buffer is handed to the output once it holds this many bytes.
const FLUSH_BYTES: usize = 1 << 20;

/// With logging, a layer running longer than this prints a progress line this often.
const PROGRESS_INTERVAL: Duration = Duration::from_secs(30);

/// Threads add their expanded-state counts to the shared progress counter in batches of
/// this many, so the counter is touched rarely even with hundreds of threads.
const PROGRESS_BATCH: u64 = 1024;

struct Verifier<'a, const MAX_CLIQUE: u32, K> {
    search_state: &'a SearchState<MAX_CLIQUE>,
    visited: DashSet<K>,
    max_size: u8,
    out: Output<'a>,
    /// Print a row per layer and progress lines within long layers.
    log: bool,
    /// States of the current layer expanded so far (in batches; only with `log`).
    expanded: AtomicU64,
    /// Bytes handed to the output (updated under the output lock).
    written: AtomicU64,
}

/// What one thread collects while expanding part of a layer.
#[derive(Default)]
struct LayerPart<const MAX_CLIQUE: u32> {
    new: Vec<State<MAX_CLIQUE>>,
    sizes: SizeCounts,
    lines: String,
    /// Expanded states not yet added to `Verifier::expanded`.
    unreported: u64,
}

impl<const MAX_CLIQUE: u32> State<MAX_CLIQUE> {
    /// Tries to build a safe set from this state (see the module docs), layer by layer in
    /// parallel. `search_state` only guides the choice of colours.
    /// With `log`, prints a row per breadth-first layer and progress lines in long layers.
    pub fn verify_loss(
        &self,
        search_state: &SearchState<MAX_CLIQUE>,
        max_size: u8,
        log: bool,
    ) -> Verification<MAX_CLIQUE> {
        self.verify_loss_into(search_state, max_size, None, log)
    }

    /// Like `verify_loss`, and also writes the safe set to `w` as an Algorithm strategy:
    ///
    /// - first line: `MQ C MS`, where `C = 2·MQ − 2` is the number of colours the
    ///   Algorithm uses and `MS` the size limit (board size);
    /// - then one line per safe-set state (normalised, below the size limit), in
    ///   breadth-first order from the start state: `<state>` followed by `l r c` for each
    ///   insert move `l r` (event positions, as in the Spoiler strategy file), where `c`
    ///   is the colour the Algorithm answers with, as its letter in the state strings
    ///   (`A` for colour 0, up to the `C`-th letter).
    ///
    /// States at the size limit have no line: the Algorithm makes no choice there, and
    /// their reductions have lines. A colour answer leading to a state above has to be
    /// normalised to find its line. The lines are complete only if the result is
    /// `Verified`; otherwise the output stops at an arbitrary point.
    pub fn algorithm_strategy(
        &self,
        search_state: &SearchState<MAX_CLIQUE>,
        max_size: u8,
        w: &mut (dyn Write + Send),
        log: bool,
    ) -> std::io::Result<Verification<MAX_CLIQUE>> {
        writeln!(w, "{} {} {}", MAX_CLIQUE, Self::EXPECTED_COLOURS - 1, max_size)?;
        let result = self.verify_loss_into(search_state, max_size, Some(&mut *w), log);
        w.flush()?;
        Ok(result)
    }

    fn verify_loss_into<'a>(
        &self,
        search_state: &'a SearchState<MAX_CLIQUE>,
        max_size: u8,
        out: Option<&'a mut (dyn Write + Send)>,
        log: bool,
    ) -> Verification<MAX_CLIQUE> {
        let out = out.map(Mutex::new);
        if max_size <= MAX_U64_KEY_SIZE + 1 {
            Verifier::<MAX_CLIQUE, u64>::new(search_state, max_size, out, log).run(*self)
        } else {
            Verifier::<MAX_CLIQUE, u128>::new(search_state, max_size, out, log).run(*self)
        }
    }
}

impl<'a, const MAX_CLIQUE: u32, K: VisitKey> Verifier<'a, MAX_CLIQUE, K> {
    fn new(
        search_state: &'a SearchState<MAX_CLIQUE>,
        max_size: u8,
        out: Output<'a>,
        log: bool,
    ) -> Self {
        Self {
            search_state,
            visited: DashSet::new(),
            max_size,
            out,
            log,
            expanded: AtomicU64::new(0),
            written: AtomicU64::new(0),
        }
    }

    /// Hands `buf` to the output (if any) and empties it. Panics on a write error.
    fn flush(&self, buf: &mut String) {
        if let Some(out) = &self.out {
            if !buf.is_empty() {
                let mut w = out.lock().unwrap_or_else(|e| e.into_inner());
                w.write_all(buf.as_bytes()).expect("cannot write the Algorithm strategy");
                self.written.fetch_add(buf.len() as u64, Relaxed);
            }
        }
        buf.clear();
    }

    fn run(&self, start: State<MAX_CLIQUE>) -> Verification<MAX_CLIQUE> {
        let start = normalized(start);
        let failed = |f: Failure<MAX_CLIQUE>| Verification::Failed {
            state: f.state,
            move_: f.move_,
            reason: f.reason,
            visited: self.visited.len(),
        };
        if self.search_state.marked_win(start) {
            let reason = "the map has a win for the start state";
            return failed(Failure { state: start, move_: None, reason });
        }
        assert!(start.size() < self.max_size, "the start state is at the size limit");
        let mut by_size = SizeCounts::default();
        self.visited.insert(K::of(&start));
        by_size[start.size() as usize] += 1;
        let mut frontier = vec![start];
        let started = Instant::now();
        if self.log {
            self.print_header();
        }
        let mut layer = 0u32;
        while !frontier.is_empty() {
            layer += 1;
            let layer_start = Instant::now();
            self.expanded.store(0, Relaxed);
            let result = std::thread::scope(|scope| {
                // The progress printer stops when `stop` is dropped (the layer is done).
                let (stop, stopped) = mpsc::channel::<()>();
                if self.log {
                    let total = frontier.len();
                    scope.spawn(move || {
                        while let Err(mpsc::RecvTimeoutError::Timeout) =
                            stopped.recv_timeout(PROGRESS_INTERVAL)
                        {
                            self.print_progress(layer, total, layer_start, started);
                        }
                    });
                }
                let result = self.expand_layer(&frontier);
                drop(stop);
                result
            });
            match result {
                Ok(LayerPart { new, sizes, mut lines, .. }) => {
                    by_size.iter_mut().zip(sizes).for_each(|(x, y)| *x += y);
                    self.flush(&mut lines);
                    if self.log {
                        self.print_row(layer, frontier.len(), new.len(), layer_start, started);
                    }
                    frontier = new;
                }
                Err(f) => {
                    if self.log {
                        println!("layer {layer} failed after {}", State::<MAX_CLIQUE>::format_elapsed_precise(started.elapsed()));
                    }
                    return failed(f);
                }
            }
        }
        Verification::Verified { by_size }
    }

    /// Expands one breadth-first layer in parallel. Each thread collects its new states,
    /// size counts and strategy lines; no shared counters except the batched progress.
    fn expand_layer(
        &self,
        frontier: &[State<MAX_CLIQUE>],
    ) -> Result<LayerPart<MAX_CLIQUE>, Failure<MAX_CLIQUE>> {
        let writing = self.out.is_some();
        let mut part = frontier
            .par_iter()
            .try_fold(LayerPart::default, |mut part, s| {
                let line = writing.then_some(&mut part.lines);
                let (new, sizes) = (&mut part.new, &mut part.sizes);
                self.safe_set_children(s, line, |c| {
                    if self.visited.insert(K::of(&c)) {
                        sizes[c.size() as usize] += 1;
                        new.push(c);
                    }
                })?;
                if part.lines.len() >= FLUSH_BYTES {
                    self.flush(&mut part.lines);
                }
                part.unreported += 1;
                if self.log && part.unreported >= PROGRESS_BATCH {
                    self.expanded.fetch_add(part.unreported, Relaxed);
                    part.unreported = 0;
                }
                Ok(part)
            })
            .try_reduce(LayerPart::default, |mut a, mut b| {
                a.new.append(&mut b.new);
                a.sizes.iter_mut().zip(b.sizes).for_each(|(x, y)| *x += y);
                a.lines.push_str(&b.lines);
                if a.lines.len() >= FLUSH_BYTES {
                    self.flush(&mut a.lines);
                }
                a.unreported += b.unreported;
                Ok(a)
            })?;
        self.expanded.fetch_add(part.unreported, Relaxed);
        part.unreported = 0;
        Ok(part)
    }

    fn print_header(&self) {
        println!();
        println!(
            "Building the safe set (MQ={}, MS={}{})",
            MAX_CLIQUE,
            self.max_size,
            if self.out.is_some() { ", writing the Algorithm strategy" } else { "" }
        );
        println!(
            "{:<6} {:<15} {:<14} {:<14} {:<13} {:<13} {:<13} {:<12} {:<11} {}",
            "layer",
            "finished",
            "elapsed",
            "total",
            "expanded",
            "new",
            "visited",
            "states/s",
            "written",
            if cfg!(target_os = "linux") { "rss" } else { "peak_rss" },
        );
    }

    /// One row per finished layer: the states it expanded and the new ones it found.
    fn print_row(
        &self,
        layer: u32,
        expanded: usize,
        new: usize,
        layer_start: Instant,
        started: Instant,
    ) {
        let elapsed = layer_start.elapsed();
        let rate = expanded as f64 / elapsed.as_secs_f64().max(1e-9);
        println!(
            "{:<6} {:<15} {:<14} {:<14} {:<13} {:<13} {:<13} {:<12.0} {:<11} {}",
            layer,
            State::<MAX_CLIQUE>::format_time_now(),
            State::<MAX_CLIQUE>::format_elapsed_precise(elapsed),
            State::<MAX_CLIQUE>::format_elapsed_precise(started.elapsed()),
            expanded,
            new,
            self.visited.len(),
            rate,
            self.written_column(),
            memory_column(),
        );
    }

    /// A progress line within a long layer.
    fn print_progress(&self, layer: u32, total: usize, layer_start: Instant, started: Instant) {
        let done = self.expanded.load(Relaxed);
        let elapsed = layer_start.elapsed();
        let rate = done as f64 / elapsed.as_secs_f64().max(1e-9);
        let eta = if done == 0 {
            "-".to_string()
        } else {
            let left = (total as u64).saturating_sub(done) as f64 / rate;
            State::<MAX_CLIQUE>::format_elapsed_precise(Duration::from_secs_f64(left))
        };
        println!(
            "  layer {layer} at {}: {done}/{total} expanded ({:.1}%), {:.0} states/s, eta {eta}, \
             layer {}, total {}, visited {}, written {}, {} {}",
            State::<MAX_CLIQUE>::format_time_now(),
            100.0 * done as f64 / total.max(1) as f64,
            rate,
            State::<MAX_CLIQUE>::format_elapsed_precise(elapsed),
            State::<MAX_CLIQUE>::format_elapsed_precise(started.elapsed()),
            self.visited.len(),
            self.written_column(),
            if cfg!(target_os = "linux") { "rss" } else { "peak_rss" },
            memory_column(),
        );
    }

    fn written_column(&self) -> String {
        if self.out.is_some() {
            format_bytes(self.written.load(Relaxed))
        } else {
            "-".to_string()
        }
    }

    /// Passes to `add` the states that rules 2 and 3 put into the safe set for the
    /// normalised state `s` (below the size limit): its reductions, and one colour
    /// outcome per insert move (or that outcome's reductions, when it is at the limit).
    /// With `line`, appends the state's line of the Algorithm strategy to it.
    fn safe_set_children(
        &self,
        s: &State<MAX_CLIQUE>,
        mut line: Option<&mut String>,
        mut add: impl FnMut(State<MAX_CLIQUE>),
    ) -> Result<(), Failure<MAX_CLIQUE>> {
        if let Some(l) = line.as_deref_mut() {
            write!(l, "{s}").unwrap();
        }
        for r in reductions(s) {
            // Not needed for soundness (the reduction would fail when visited), but it
            // gives an earlier and clearer failure.
            if self.search_state.marked_win(r) {
                let reason = "a reduction leads to a state the map marks as winning";
                return Err(Failure { state: *s, move_: None, reason });
            }
            add(r);
        }
        for move_ in s.moves() {
            let Move(start, end) = move_.move_;
            let mut has_colour = false;
            let mut best: Option<(Rank, u8, Targets<MAX_CLIQUE>)> = None;
            for colour in s.allowed_colours_for_segment(start, end) {
                has_colour = true;
                let mut child = *s;
                child.insert_segment(start, end, colour);
                let child = normalized(child);
                if let Some((rank, targets)) = self.assess(child) {
                    if best.as_ref().is_none_or(|(r, _, _)| rank < *r) {
                        best = Some((rank, colour, targets));
                    }
                }
            }
            if !has_colour {
                let reason = "an insert move leaves the Algorithm without an allowed colour";
                return Err(Failure { state: *s, move_: Some(move_.move_), reason });
            }
            match best {
                Some((_, colour, targets)) => {
                    if let Some(l) = line.as_deref_mut() {
                        write!(l, " {start} {end} {}", (b'A' + colour) as char).unwrap();
                    }
                    targets.into_iter().for_each(&mut add)
                }
                None => {
                    let reason = "every allowed colour leads to a state the map marks as winning";
                    return Err(Failure { state: *s, move_: Some(move_.move_), reason });
                }
            }
        }
        if let Some(l) = line {
            l.push('\n');
        }
        Ok(())
    }

    /// `None` when the map marks the normalised colour outcome `child` as a win.
    /// Otherwise its rank and what goes into the safe set for it. Preference: already in
    /// the safe set, then found losing by the search (deepest first), then never looked
    /// at. The search stops at the first colour that refutes a move, so most other
    /// colours are unknown, and an unknown one may be a win for Builder.
    fn assess(&self, child: State<MAX_CLIQUE>) -> Option<(Rank, Targets<MAX_CLIQUE>)> {
        let ss = self.search_state;
        if child.size() < self.max_size {
            let rank = match ss.status(&child) {
                FindStatus::Winning(_) => return None,
                FindStatus::Losing { depth } => found_losing(depth),
                FindStatus::InProgress | FindStatus::Unknown => {
                    if ss.marked_win(child) {
                        return None;
                    }
                    UNKNOWN
                }
            };
            let rank = if self.visited.contains(&K::of(&child)) { IN_SAFE_SET } else { rank };
            return Some((rank, SmallVec::from_elem(child, 1)));
        }
        // At the size limit: wins are stored, losses (by default) are not, so it counts
        // as found losing when both its reductions are, at the smaller depth.
        if ss.status(&child).is_winning() {
            return None;
        }
        let targets: Targets<MAX_CLIQUE> = reductions(&child).collect();
        let mut depth = Some(u8::MAX);
        let mut all_visited = true;
        for r in &targets {
            match ss.status(r) {
                FindStatus::Winning(_) => return None,
                FindStatus::Losing { depth: d } => depth = depth.map(|m| m.min(d)),
                FindStatus::InProgress | FindStatus::Unknown => {
                    if ss.marked_win(*r) {
                        return None;
                    }
                    depth = None;
                }
            }
            all_visited &= self.visited.contains(&K::of(r));
        }
        let rank = if all_visited { IN_SAFE_SET } else { depth.map_or(UNKNOWN, found_losing) };
        Some((rank, targets))
    }
}

#[cfg(test)]
mod test {
    use super::*;
    use crate::find::FindResult;

    /// Searches depths `3..=depth` (stopping at a win), then verifies the loss.
    fn search_and_verify<const MQ: u32>(max_size: u8, depth: u8) -> Verification<MQ> {
        let _lock = super::super::SEARCH_TEST_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let search_state = SearchState::<MQ>::new();
        let root = State::<MQ>::new();
        let won = (3..=depth)
            .any(|d| matches!(root.find_strategy(&search_state, d, max_size), FindResult::Winning));
        assert!(!won, "MQ={MQ}, MS={max_size}: the search found a win");
        let result = root.verify_loss(&search_state, max_size, false);
        println!("MQ={MQ}, MS={max_size}, d={depth}: {result}, map {}", search_state.map.len());
        result
    }

    #[test]
    fn verifies_real_losses() {
        assert!(search_and_verify::<3>(4, 10).is_verified());
        assert!(search_and_verify::<4>(6, 10).is_verified());
        assert!(search_and_verify::<4>(7, 20).is_verified());
    }

    /// Builder wins MQ=3, MS=5 at depth 7 and MQ=4, MS=8 at depth 13: a search cut short
    /// before that must not verify.
    #[test]
    fn rejects_unfinished_searches() {
        assert!(!search_and_verify::<3>(5, 5).is_verified());
        assert!(!search_and_verify::<4>(8, 10).is_verified());
    }

    /// Searches, writes the Algorithm strategy and checks the file on its own (without the
    /// map): every line is a normalised state below the limit with exactly its insert moves,
    /// each answered with an allowed colour whose outcome (or, at the limit, both of the
    /// outcome's reductions) has a line, and the reductions of every line have lines.
    fn check_algorithm_strategy<const MQ: u32>(max_size: u8, depth: u8) {
        let mut out = Vec::new();
        {
            let _lock = super::super::SEARCH_TEST_LOCK.lock().unwrap_or_else(|e| e.into_inner());
            let search_state = SearchState::<MQ>::new();
            let root = State::<MQ>::new();
            for d in 3..=depth {
                root.find_strategy(&search_state, d, max_size);
            }
            let result = root.algorithm_strategy(&search_state, max_size, &mut out, false).unwrap();
            assert!(result.is_verified(), "{result}");
        }
        let text = String::from_utf8(out).unwrap();
        let mut lines = text.lines();
        let colours = State::<MQ>::EXPECTED_COLOURS - 1;
        assert_eq!(lines.next().unwrap(), format!("{MQ} {colours} {max_size}"));
        let mut strategy = std::collections::HashMap::new();
        for line in lines {
            let mut words = line.split(' ');
            let s = State::<MQ>::from_string(words.next().unwrap());
            let words: Vec<&str> = words.collect();
            assert_eq!(words.len() % 3, 0, "{line}");
            let answers: Vec<(Move, u8)> =
                words
                    .chunks(3)
                    .map(|w| {
                        let [c] = w[2].as_bytes() else { panic!("{line}: bad colour {}", w[2]) };
                        assert!(c.is_ascii_uppercase(), "{line}: bad colour {}", w[2]);
                        (Move(w[0].parse().unwrap(), w[1].parse().unwrap()), c - b'A')
                    })
                    .collect();
            assert!(strategy.insert(s.data, (s, answers)).is_none(), "{s} listed twice");
        }
        let listed = |s: &State<MQ>| strategy.contains_key(&s.data);
        assert!(listed(&State::new()), "no line for the start state");
        for (s, answers) in strategy.values() {
            assert_eq!(normalized(*s).data, s.data, "{s} is not normalised");
            assert!(s.size() < max_size, "{s} is at the size limit");
            let moves: Vec<Move> = s.moves().map(|m| m.move_).collect();
            let answered: Vec<Move> = answers.iter().map(|(m, _)| *m).collect();
            assert_eq!(moves, answered, "{s}: wrong set of insert moves");
            for r in reductions(s) {
                assert!(listed(&r), "{s}: reduction {r} has no line");
            }
            for &(Move(a, b), c) in answers {
                assert!(c < colours, "{s}: colour {c} out of range");
                assert!(s.allowed_colours_for_segment(a, b).any(|x| x == c), "{s} {a} {b}: colour {c} not allowed");
                let mut child = *s;
                child.insert_segment(a, b, c);
                let child = normalized(child);
                if child.size() < max_size {
                    assert!(listed(&child), "{s} {a} {b} {c}: {child} has no line");
                } else {
                    for r in reductions(&child) {
                        assert!(listed(&r), "{s} {a} {b} {c}: reduction {r} of {child} has no line");
                    }
                }
            }
        }
    }

    #[test]
    fn writes_checkable_algorithm_strategies() {
        check_algorithm_strategy::<3>(4, 10);
        check_algorithm_strategy::<4>(6, 10);
        check_algorithm_strategy::<4>(7, 20);
    }

    /// Without any map knowledge, a won game still cannot be verified.
    #[test]
    fn rejects_won_game_with_empty_map() {
        let result = State::<3>::new().verify_loss(&SearchState::<3>::new(), 5, false);
        assert!(!result.is_verified(), "{result}");
    }

    /// Both key types give the same safe set size and per-size counts.
    #[test]
    fn key_types_agree() {
        let _lock = super::super::SEARCH_TEST_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let search_state = SearchState::<4>::new();
        let root = State::<4>::new();
        for d in 3..=16 {
            root.find_strategy(&search_state, d, 7);
        }
        // With a fixed map the traversal can still differ between runs (the colour choice
        // depends on which states other threads visited first), so compare one thread.
        let pool = rayon::ThreadPoolBuilder::new().num_threads(1).build().unwrap();
        let (a, b) = pool.install(|| {
            (
                Verifier::<4, u64>::new(&search_state, 7, None, false).run(root),
                Verifier::<4, u128>::new(&search_state, 7, None, false).run(root),
            )
        });
        assert!(a.is_verified() && b.is_verified());
        assert_eq!(a.by_size(), b.by_size());
    }

    /// The `u64` key is injective on reachable states below the size limit (with their
    /// limits): compared with the full `u128` state over a breadth-first sample.
    #[test]
    fn u64_keys_are_injective() {
        let mut keys = std::collections::HashMap::<u64, u128>::new();
        let mut frontier = vec![State::<4>::new()];
        let mut seen = std::collections::HashSet::<u128>::new();
        while let Some(s) = frontier.pop() {
            if seen.len() >= 300_000 || !seen.insert(s.data) {
                continue;
            }
            let previous = keys.insert(u64::of(&s), s.data);
            assert!(previous.is_none_or(|p| p == s.data), "{s} collides");
            let mut next: Vec<State<4>> = reductions(&s).collect();
            if s.size() < MAX_U64_KEY_SIZE {
                for m in s.moves() {
                    let Move(a, b) = m.move_;
                    for c in s.allowed_colours_for_segment(a, b) {
                        let mut child = s;
                        child.insert_segment(a, b, c);
                        next.push(normalized(child));
                    }
                }
            }
            frontier.extend(next);
        }
        assert!(keys.len() >= 300_000);
        assert!(seen.iter().any(|&d| State::<4> { data: d }.size() == MAX_U64_KEY_SIZE));
    }
}
