#!/bin/sh
# Starts a throw-away SQN standalone (own settings, own port, no questions before a change, no audio to the model) and
# prints its process id. Stop it with `kill <pid>`. It needs a developer build (-DSQN_DEV_TOOLS=ON) for SQN_MCP_PORT.
#
#   start_instance.sh "build/product/src/plugin/sqn_plugin_artefacts/Release/Standalone/Sine Qua Non.app" DIR [PORT]
set -eu
app=$1
dir=$2
port=${3:-47850}
[ "$port" != 47800 ] || { echo "47800 is the port of the person's own SQN" >&2; exit 1; }
mkdir -p "$dir"
cat > "$dir/settings.xml" <<XML
<?xml version="1.0" encoding="UTF-8"?>
<PROPERTIES>
  <VALUE name="mcp_enabled" val="1"/>
  <VALUE name="mcp_confirm" val="0"/>
  <VALUE name="mcp_audio" val="0"/>
</PROPERTIES>
XML
open -g -n --env "SQN_USER_DIR=$dir" --env "SQN_MCP_PORT=$port" "$app"
i=0
while [ $i -lt 100 ]; do
    pid=$(lsof -nP -t -iTCP:"$port" -sTCP:LISTEN || true)
    [ -n "$pid" ] && [ -f "$dir/mcp/token" ] && { echo "$pid"; exit 0; }
    sleep 0.2
    i=$((i + 1))
done
echo "no server on port $port" >&2
exit 1
