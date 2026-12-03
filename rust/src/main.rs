use clap::Parser;
mod find;
mod memory;
mod moves;
mod print_strategy;
mod state;
mod stats;

use crate::{
    find::{root::StatsSink, search_state::SearchState, FindResult},
    state::State,
};
use serde_json::json;
use std::{io::Write, time::Instant};

#[derive(Parser, Debug)]
#[command(about = "Search for a winning strategy and write it to a file")]
struct Args {
    /// Maximum clique size (1..=5)
    #[arg(short = 'q', long, default_value_t = 4, value_parser = clap::value_parser!(u32).range(1..=5))]
    max_clique: u32,

    /// Search depth
    #[arg(short, long, default_value_t = 255)]
    depth: u8,

    /// Maximum state size
    #[arg(short = 's', long, default_value_t = 8)]
    max_size: u8,

    /// Output file for the strategy
    #[arg(short, long, default_value = "strategy.txt")]
    output: String,

    /// Write per-depth statistics as JSON lines to this file. Counters and detailed map
    /// statistics are included only when built with `--features stats`.
    #[arg(long)]
    stats_json: Option<String>,

    /// Also store losing states at the size limit. By default they're re-evaluated from
    /// their reductions instead, which uses ~5-14x less memory at the same speed, but gives
    /// larger strategy files. See `SearchState::store_at_limit`.
    #[arg(long)]
    store_at_limit: bool,

    /// Reserve room for about this many stored states up front (e.g. the count of a
    /// previous run). Avoids growing the map, which leaves freed tables behind. 0 = grow
    /// as needed.
    #[arg(long, default_value_t = 0)]
    capacity: usize,

    /// After a losing search, check the loss independently: build a safe set of states
    /// from which the Algorithm survives forever (see `find/verify.rs`)
    #[arg(long)]
    verify_loss: bool,

    /// After a losing search, write a strategy for the Algorithm (with `2·MQ − 2` colours on
    /// boards of at most `--max-size` segments) to this file: the safe set of
    /// `--verify-loss`, with the colour answering each insert move. Implies `--verify-loss`.
    /// The file is removed if the verification fails. Format: `State::algorithm_strategy`.
    #[arg(long)]
    algorithm_strategy: Option<String>,

    /// End the search (losing) after this many consecutive quiet depths: no state count
    /// changed, below the size limit or at it. Off by default: a losing search runs to
    /// `--depth`.
    #[arg(long, value_parser = clap::value_parser!(u8).range(1..))]
    stop_after_quiet: Option<u8>,

    /// Label stored in the statistics file, to tell runs apart when comparing them
    #[arg(long, default_value = "")]
    label: String,
}

fn write_record(file: &mut std::fs::File, record: serde_json::Value) {
    if let Err(e) = writeln!(file, "{record}").and_then(|_| file.flush()) {
        eprintln!("warning: could not write stats record: {e}");
    }
}

fn run<const MAX_CLIQUE: u32>(args: &Args) {
    println!(
        "Out: {} (MQ: {MAX_CLIQUE}, D: {}, MS: {})",
        args.output, args.depth, args.max_size
    );
    let mut stats_file = args.stats_json.as_ref().map(|path| {
        std::fs::File::create(path)
            .unwrap_or_else(|e| panic!("cannot create stats file {path}: {e}"))
    });
    if let Some(file) = stats_file.as_mut() {
        write_record(
            file,
            json!({
                "type": "run",
                "label": args.label,
                "mq": MAX_CLIQUE,
                "ms": args.max_size,
                "max_depth": args.depth,
                "threads": rayon::current_num_threads(),
                "store_at_limit": args.store_at_limit,
                "capacity": args.capacity,
                "verify_loss": args.verify_loss,
                "algorithm_strategy": args.algorithm_strategy,
                "stop_after_quiet": args.stop_after_quiet,
                "stats_enabled": stats::ENABLED,
                "started": chrono::Local::now().to_rfc3339(),
            }),
        );
    }
    let sink: Option<StatsSink> = stats_file
        .as_ref()
        .map(|f| Box::new(f.try_clone().expect("cannot clone stats file handle")) as StatsSink);

    let start = Instant::now();
    let state = State::<MAX_CLIQUE>::new();
    let search_state = SearchState::with_capacity(args.capacity)
        .with_store_at_limit(args.store_at_limit);
    let outcome = state.find_strategy_root(
        &search_state,
        args.depth,
        args.max_size,
        sink,
        args.stop_after_quiet,
    );
    let result = outcome.result;
    let total = start.elapsed();
    println!("\n\n{:?}", result);
    println!("Visited states: {}", search_state.map.len());
    let verify = args.verify_loss || args.algorithm_strategy.is_some();
    let verification = (verify && matches!(result, FindResult::Losing)).then(|| {
        let verify_start = Instant::now();
        let verification = match &args.algorithm_strategy {
            None => state.verify_loss(&search_state, args.max_size, true),
            Some(path) => {
                let file = std::fs::File::create(path).expect("cannot create the strategy file");
                let mut w = std::io::BufWriter::with_capacity(1 << 20, file);
                let verification = state
                    .algorithm_strategy(&search_state, args.max_size, &mut w, true)
                    .expect("cannot write the Algorithm strategy");
                drop(w);
                if verification.is_verified() {
                    println!("Algorithm strategy written to {path}");
                } else {
                    std::fs::remove_file(path).expect("cannot remove the incomplete strategy");
                }
                verification
            }
        };
        let elapsed = verify_start.elapsed();
        println!("Loss verification: {verification} in {:.3}s", elapsed.as_secs_f64());
        let mut record = json!({
            "result": if verification.is_verified() { "verified" } else { "failed" },
            "visited_states": verification.visited(),
            "visited_by_size": verification.by_size(),
            "time_ms": elapsed.as_secs_f64() * 1000.0,
        });
        if !verification.is_verified() {
            record["failure"] = json!(verification.to_string());
        }
        record
    });
    if let Some(file) = stats_file.as_mut() {
        write_record(
            file,
            json!({
                "type": "end",
                "result": match result { FindResult::Winning => "win", FindResult::Losing => "lose" },
                "total_ms": total.as_secs_f64() * 1000.0,
                "visited_states": search_state.map.len(),
                "map_capacity": search_state.map.capacity(),
                "strategy_file": matches!(result, FindResult::Winning).then_some(&args.output),
                "stopped_quiet_at": outcome.stopped_quiet,
                "verify_loss": verification,
            }),
        );
    }
    if let FindResult::Winning { .. } = result {
        let mut file = std::fs::File::create(&args.output).unwrap();
        state.print_strategy(&search_state, &mut file);
        // let mut file = std::fs::File::create("draw.tex").unwrap();
        // let graph = state.graph_strategy(&search_state);
        // graph.print_tikz(&mut file).unwrap();
    }
}

fn main() {
    let args = Args::parse();
    match args.max_clique {
        1 => run::<1>(&args),
        2 => run::<2>(&args),
        3 => run::<3>(&args),
        4 => run::<4>(&args),
        5 => run::<5>(&args),
        _ => unreachable!("max_clique validated by clap to be in 1..=5"),
    }
}
