---------------------------------------------------------------------------
-- vid_probe_pkg.vhd: tb_vplayer's probe and cart-model signals (copied from
-- the diag project's cyc_probe_pkg.vhd, tools/ghdl/, and extended). The
-- sim-only patched copies of address_decoder.vhdl and atari800core.vhd
-- assign/read them (run_vplayer.py's PATCHES); tb_vplayer drives vid_d.
--   cyc_s4_n, cyc_s5_n, cyc_cctl_n   the emulated cartridge's selects as
--       address_decoder decodes them for the access in hand
--   cyc_refresh   ANTIC_REFRESH_CYCLE: ANTIC's refresh cycle
--   vid_a   ADDR_next(7:0): the low address byte of the access in hand
--   vid_d   what the cart model answers a read of $D5xx with: the byte of
--       the current scan line's block at vid_a (tb_vplayer)
--
-- For use with Mark Watson's Atari800 core ((c) 2013 mark watson), under
-- its terms: non-commercial use only. Mark Watson's notice: "I am happy
-- for anyone to use this for non-commercial use. If my vhdl files are used
-- commercially or otherwise sold, please contact me for explicit
-- permission at scrameta (gmail). This applies for source and binary form
-- and derived works."
---------------------------------------------------------------------------
library ieee;
use ieee.std_logic_1164.all;

package vid_probe_pkg is
	signal cyc_s4_n, cyc_s5_n, cyc_cctl_n, cyc_refresh : std_logic;
	signal vid_a : std_logic_vector(7 downto 0);
	signal vid_d : std_logic_vector(7 downto 0) := x"FF";
end vid_probe_pkg;
