# Local models against the MCP server

`agent_loop.py` lets a model served by LM Studio (OpenAI-compatible API on `127.0.0.1:1234`) work with SQN over MCP,
checks the resulting patch and times every step. Standard library only.

Use a throw-away instance: the tasks load presets, change the sound and delete the presets in its user folder. The script
refuses port 47800.

```sh
cmake -S . -B build/product -G Ninja -DCMAKE_BUILD_TYPE=Release -DSQN_DEV_TOOLS=ON
cmake --build build/product --target sqn_plugin_Standalone
dir=$(mktemp -d)
pid=$(tools/local-models/start_instance.sh \
  "build/product/src/plugin/sqn_plugin_artefacts/Release/Standalone/Sine Qua Non.app" "$dir" 47850)

lms load qwen/qwen3.8-27b -c 32768 --parallel 1
tools/local-models/agent_loop.py sizes --user-dir "$dir"
tools/local-models/agent_loop.py cold  --user-dir "$dir" --model qwen/qwen3.8-27b --variant all --reps 2
tools/local-models/agent_loop.py run   --user-dir "$dir" --model qwen/qwen3.8-27b --variant small --reasoning none --out runs.jsonl
tools/local-models/agent_loop.py report runs.jsonl
lms unload --all
kill "$pid"
```

- `--variant all` gives the model every tool, `small` the ten the tasks need.
- `--label` names a variant in the results, for example `before` and `after`. To compare two builds, keep a copy of the old
  app and start it with another folder and port.
- `cold` is the first message of a chat: the model has to read the whole tool list before it says anything.
- The load average is written into every result: a timing taken while something else was busy shows it.

The tasks are a to h in `TASKS`; each has a check of the patch or of the files afterwards, so a model that only says it did
something fails. The checks are coarse (for "darker": the measured brightness fell by at least a tenth).
