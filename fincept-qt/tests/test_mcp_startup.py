"""Run with FINCEPT_TEST_BINARY pointing to the no-auth executable."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import zlib


# ADS restores both visible panels before the deferred MCP initialization runs.
LAYOUT = b"""<QtAdvancedDockingSystem Version="1" UserVersion="0" Containers="1">
<Container Floating="0"><Splitter Orientation="-" Count="1">
<Splitter Orientation="|" Count="2">
<Area Tabs="1" Current="settings"><Widget Name="settings" Closed="0"/></Area>
<Area Tabs="1" Current="mcp_servers"><Widget Name="mcp_servers" Closed="0"/></Area>
<Sizes>700 700</Sizes></Splitter><Sizes>900</Sizes></Splitter></Container>
</QtAdvancedDockingSystem>"""


@unittest.skipUnless(os.environ.get("FINCEPT_TEST_BINARY"), "requires a built no-auth terminal")
class McpStartup(unittest.TestCase):
    def test_visible_marketplace_can_read_servers_during_initialization(self):
        binary = Path(os.environ["FINCEPT_TEST_BINARY"]).resolve(strict=True)
        with tempfile.TemporaryDirectory() as folder:
            home = Path(folder)
            data = home / "data"
            settings = data / "settings/FinceptCommunity/FinceptTerminalCommunity.ini"
            settings.parent.mkdir(parents=True)
            # qCompress prepends the original byte count in network order.
            compressed = struct.pack(">I", len(LAYOUT)) + zlib.compress(LAYOUT)
            escaped = "".join(f"\\x{byte:02x}" for byte in compressed)
            settings.write_text(
                '[window_0]\ndock_layout="@ByteArray(' + escaped + ')"\n'
                'dock_layout_version=5\nlast_screen=mcp_servers\n',
                encoding="ascii",
            )
            env = dict(os.environ, HOME=folder, CFFIXED_USER_HOME=folder, FINCEPT_DATA_DIR=str(data),
                       FINCEPT_LOG_LEVEL="debug")
            try:
                run = subprocess.run([binary, "--smoke-test"], cwd=home, env=env, capture_output=True,
                                     timeout=90, text=True, errors="replace")
            except subprocess.TimeoutExpired:
                self.fail("Startup stalled with the MCP marketplace visible")
            self.assertEqual(run.returncode, 0, run.stderr[-600:])
            self.assertIn("[Smoke] exit 0", run.stderr)
            log = (data / "logs/fincept.log").read_text(errors="replace")
            visible = log.find("[McpServers] Screen constructed")
            self.assertGreaterEqual(visible, 0, "MCP page did not open")
            self.assertGreater(log.find("[McpManager] MCP server configs loaded"), visible,
                               "Test did not restore the page before initialization")


if __name__ == "__main__":
    unittest.main()
