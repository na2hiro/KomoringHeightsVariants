mod position;
mod search;

use std::io::{self, BufRead, Write};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, mpsc};
use std::thread::{self, JoinHandle};
use std::time::Duration;

use crate::position::{Root, parse_move};
use crate::search::{Limits, MAX_DEPTH};

struct SearchRequest {
    limits: Limits,
    mate: bool,
    wait_for_stop: bool,
}

impl SearchRequest {
    fn parse(mut tokens: &[&str], root: &Root) -> Result<Self, String> {
        let mate = tokens.first() == Some(&"mate");
        let mut time_ms = None;
        let mut infinite = false;
        if mate {
            match tokens {
                [_, "infinite", remaining @ ..] => {
                    infinite = true;
                    tokens = remaining;
                }
                [_, milliseconds, remaining @ ..] => {
                    time_ms = Some(number("mate", milliseconds)?);
                    tokens = remaining;
                }
                _ => return Err("go mate requires milliseconds or infinite".into()),
            }
        }

        let mut depth = None;
        let mut nodes = None;
        let mut remaining_ms = [None; 2];
        let mut increment_ms = [0; 2];
        let mut byoyomi_ms = 0;
        let mut moves_to_go = 30;
        let mut root_moves = None;
        while let Some((key, remaining)) = tokens.split_first() {
            tokens = remaining;
            match *key {
                "infinite" => infinite = true,
                "searchmoves" => {
                    if tokens.is_empty() {
                        return Err("searchmoves requires at least one move".into());
                    }
                    root_moves = Some(
                        tokens
                            .iter()
                            .map(|mv| parse_move(&root.position, mv))
                            .collect::<Result<Vec<_>, _>>()?,
                    );
                    break;
                }
                "depth" | "nodes" | "movetime" | "btime" | "wtime" | "binc" | "winc"
                | "byoyomi" | "movestogo" => {
                    let Some((value, remaining)) = tokens.split_first() else {
                        return Err(format!("{key} requires a number"));
                    };
                    let value = number(key, value)?;
                    tokens = remaining;
                    match *key {
                        "depth" => {
                            if !(1..=u64::from(MAX_DEPTH)).contains(&value) {
                                return Err(format!("depth must be between 1 and {MAX_DEPTH}"));
                            }
                            depth = Some(value as u32);
                        }
                        "nodes" => nodes = (value != 0).then_some(value),
                        "movetime" => time_ms = Some(value),
                        "btime" => remaining_ms[0] = Some(value),
                        "wtime" => remaining_ms[1] = Some(value),
                        "binc" => increment_ms[0] = value,
                        "winc" => increment_ms[1] = value,
                        "byoyomi" => byoyomi_ms = value,
                        "movestogo" => moves_to_go = value.max(1),
                        _ => unreachable!(),
                    }
                }
                _ => {}
            }
        }

        let side = root.position.side_to_move().index();
        let time_ms = if infinite {
            None
        } else {
            time_ms.or_else(|| {
                if remaining_ms[side].is_some() || increment_ms[side] != 0 || byoyomi_ms != 0 {
                    Some(
                        (remaining_ms[side].unwrap_or(0) / moves_to_go)
                            .saturating_add(increment_ms[side])
                            .saturating_add(byoyomi_ms),
                    )
                } else if depth.is_none() && nodes.is_none() {
                    Some(1000)
                } else {
                    None
                }
            })
        };
        Ok(Self {
            limits: Limits {
                depth: depth.unwrap_or(MAX_DEPTH),
                nodes,
                time: time_ms.map(|ms| Duration::from_millis(ms.max(1))),
                root_moves,
            },
            mate,
            wait_for_stop: infinite && !mate,
        })
    }
}

fn number(key: &str, text: &str) -> Result<u64, String> {
    text.parse()
        .map_err(|_| format!("{key} requires a nonnegative integer"))
}

struct Worker {
    stop: Arc<AtomicBool>,
    release: mpsc::Sender<()>,
    handle: JoinHandle<()>,
}

impl Worker {
    fn start(root: Root, request: SearchRequest) -> Self {
        let stop = Arc::new(AtomicBool::new(false));
        let worker_stop = Arc::clone(&stop);
        let (release, wait) = mpsc::channel();
        let handle = thread::spawn(move || {
            let result = search::solve(root.clone(), &request.limits, &worker_stop);
            if request.wait_for_stop {
                let _ = wait.recv();
            }
            match result {
                search::Result::Mate(line) => {
                    let line = search::format_line(root.position, line);
                    if request.mate {
                        respond(&format!("checkmate {line}"));
                    } else {
                        let first = line.split_whitespace().next().unwrap_or("resign");
                        respond(&format!("bestmove {first}"));
                    }
                }
                search::Result::NoMate if request.mate => respond("checkmate nomate"),
                search::Result::Unknown if request.mate => respond("checkmate timeout"),
                _ => respond("bestmove resign"),
            }
        });
        Self {
            stop,
            release,
            handle,
        }
    }

    fn finish(self) {
        self.stop.store(true, Ordering::Relaxed);
        let _ = self.release.send(());
        if self.handle.join().is_err() {
            respond("info string chushogi search failed");
        }
    }
}

fn respond(text: &str) {
    let mut out = io::stdout().lock();
    let _ = writeln!(out, "{text}");
    let _ = out.flush();
}

fn invalid_go(mate: bool, error: &str) {
    respond(&format!("info string {error}"));
    respond(if mate {
        "checkmate timeout"
    } else {
        "bestmove resign"
    });
}

fn main() {
    let mut root = Some(Root::start());
    let mut worker: Option<Worker> = None;
    for line in io::stdin().lock().lines().map_while(Result::ok) {
        let tokens: Vec<_> = line.split_ascii_whitespace().collect();
        match tokens.as_slice() {
            ["usi"] => respond(concat!(
                "id name KomoringHeights Chushogi\n",
                "id author KomoringHeights contributors, minase-core by stepney141\n",
                "option name USI_Variant type combo default chushogi var chushogi\n",
                "usiok",
            )),
            ["isready"] => respond("readyok"),
            ["setoption", "name", name, "value", value]
                if name.eq_ignore_ascii_case("USI_Variant")
                    && !value.eq_ignore_ascii_case("chushogi") =>
            {
                respond("info string this build accepts USI_Variant chushogi");
            }
            ["usinewgame"] => {
                if let Some(old) = worker.take() {
                    old.finish();
                }
                root = Some(Root::start());
            }
            ["position", arguments @ ..] => {
                if let Some(old) = worker.take() {
                    old.finish();
                }
                root = match Root::from_command(arguments) {
                    Ok(position) => Some(position),
                    Err(error) => {
                        respond(&format!("info string invalid chushogi position: {error}"));
                        None
                    }
                };
            }
            ["go", arguments @ ..] => {
                if let Some(old) = worker.take() {
                    old.finish();
                }
                let mate = arguments.first() == Some(&"mate");
                let Some(position) = &root else {
                    invalid_go(mate, "send a valid chushogi position");
                    continue;
                };
                match SearchRequest::parse(arguments, position) {
                    Ok(request) => worker = Some(Worker::start(position.clone(), request)),
                    Err(error) => invalid_go(mate, &error),
                }
            }
            ["stop"] | ["gameover", ..] => {
                if let Some(old) = worker.take() {
                    old.finish();
                }
            }
            ["moves"] => respond(&root.as_ref().map_or_else(String::new, Root::moves)),
            ["d"] => {
                if let Some(position) = &root {
                    respond(&format!("sfen {}", position.sfen()));
                }
            }
            ["side"] => {
                if let Some(position) = &root {
                    respond(match position.position.side_to_move() {
                        minase_core::Color::Black => "black",
                        minase_core::Color::White => "white",
                    });
                } else {
                    respond("black");
                }
            }
            ["mated"] => respond(if root.as_ref().is_some_and(search::mated) {
                "1"
            } else {
                "0"
            }),
            ["quit"] => break,
            _ => {}
        }
    }
    if let Some(old) = worker {
        old.finish();
    }
}
