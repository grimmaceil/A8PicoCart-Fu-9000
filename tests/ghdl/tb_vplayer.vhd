---------------------------------------------------------------------------
-- tb_vplayer.vhd: the Atari800_Faults core's bus, one record a machine
-- cycle, in the diag project's cycle trace format (docs/design/
-- cycle-trace-format.md there), with the A8PicoCart's video player's cart
-- model on the $D5xx bus: the REAL 6502 player (cplayer.asm's mplayer, in the .car's
-- $BE10-$BFFF) runs against it on the core's NTSC or PAL logic, and
-- check_video.py reads the trace.
--
-- It is the diag project's tools/ghdl/tb_cycledump.vhd (the core's own
-- whole-core bench top, sim/core/tb_core.vhd, with the cycle dump put in;
-- the clocks, mister_glue, fault_config, fault_file, atari800top,
-- sdram_model and the timeline to the release are tb_core's, unchanged),
-- copied here and extended: the header's video byte (VIDEO), and the model
-- below. It is copied into a scratch copy of the core's tree to be built
-- (run_vplayer.py): neither the core's repo nor the diag repo changes.
--
-- The cart model. $A000-$BFFF is the core's own emulated 8K cartridge (the
-- .car: picture bytes, the display list, `start` and its loader, the
-- header; static: one picture). $D5xx is the model, because the core's
-- cartridge types have no such register file: address_decoder's CCTL read
-- returns vid_d (run_vplayer.py's patch), which this file drives from
-- vid_a, the low address byte, as core 1 serves lp[addr & 0xFF]
-- (cart_engines.h, emulate_video): MEM(vid_at + vid_a), MEM being
-- CART_FILE's bytes (mkvid.py: the player's RAM image, pages 0 and 1, then
-- a field's 263 records for an NTSC ANTIC and 313 for a PAL one, 8 bytes
-- each: cvideo.c's cv_build_field) and $FF past them. vid_at is
--   page 0 of the image until a write says otherwise (the sign-in page)
--   writes $D5F0 VID_IMG    page (data bit 0) of the image
--          $D5F2 VID_START  this field's record 0; its data (the 6502's MACH,
--                           video.h's VID_M_*): bit 0, a PAL ANTIC, picks the
--                           field (313 records, else 263), as core 0 makes
--                           fields of ANTIC's lines (bit 2, an NTSC GTIA, says
--                           only the hues: the model's records have none).
--                           The first is taken (the firmware's core 0 may want
--                           a field more: WAIT, and the 6502's VID_START again)
--          $D5F4 VID_FIELD  the next slot: from the top (records 0-200) the bottom (201 on),
--                           from the bottom the next field's top (the same table)
--   the 6502's write to WSYNC (A0-A12 $140A, as core 1 matches it)  the next
--          record, never past the slot's last (record 200; 262 or 312); on a
--          page of the image none
-- vid_at changes at the clock of the write's record; the 6502 reads the
-- cart 4 cycles later at the soonest (STA VID_START / LDA MARKER), where
-- the real cart (core 1) has three bus cycles to change it.
--
-- Derived from Mark Watson's Atari800 core ((c) 2013 mark watson) and
-- under the same terms: non-commercial use only. Mark Watson's notice:
-- "I am happy for anyone to use this for non-commercial use. If my vhdl
-- files are used commercially or otherwise sold, please contact me for
-- explicit permission at scrameta (gmail). This applies for source and
-- binary form and derived works." The Atari800_Faults .rbf is never sold,
-- or bundled with anything sold.
---------------------------------------------------------------------------
-- Generics: CASE_FILE (tb_core's case format; records 1 status, 2 cart,
-- 9 stop and 11 heartbeat are used, the rest ignored: the status' NTSC bit
-- clear makes the core PAL), MEM_FILE (the SDRAM image), TRACE_FILE (the
-- cycle trace), CART_FILE (the $D5xx bytes), MACHINE (the header's: 0 a
-- 400/800), VIDEO (the header's video byte: 0 NTSC, 1 PAL; check_video.py
-- takes the standard from it), NAME (the header's: the cartridge's name).
--
-- The timeline to the release is tb_core's (its header): the Atari is in
-- reset for 8192 + 2^20 + 1024 + 64 clk_sys clocks and a few more, then
-- ARESET falls: the release.
--
-- The trace. A machine cycle runs from one ANTIC_ENABLE_179 pulse to the
-- next (16 clk_sys clocks; shared_enable.vhdl); cycle 0 runs from the
-- release to the first pulse. The record's clock is the cycle's count from
-- the release: the trace has no reset hold (the header's is 0). In each
-- cycle the core makes at most one access (address_decoder's state
-- machine: ANTIC before the 6502), which ends in the clock where
-- MEMORY_READY_ANTIC or MEMORY_READY_CPU is high: the record is that
-- clock's
--   who      dma (MEMORY_READY_ANTIC) or cpu (MEMORY_READY_CPU)
--   address  PBI_ADDR_INT
--   R/W      a read for ANTIC; the 6502's R_W_N
--   data     a write: WRITE_DATA(7:0); a read: MEMORY_DATA(7:0). A bit
--            that is 'U' or 'X' is written as 0 (NMIST's bit 5 has no
--            reset in the core: antic.vhdl:173)
--   selects  address_decoder's emu_cart_s4_n, emu_cart_s5_n and
--            emu_cart_cctl_n (vid_probe_pkg)
-- A cycle with no access: if ANTIC_REFRESH_CYCLE was high in it, a refresh
-- cycle (who dma, address $0000, a read, data $FF, no select: the core
-- fetches nothing then; shared_enable's skip_cycle); else an idle one (who
-- idle, $FFFF, a read, $FF). A second access in one cycle is counted, not
-- written ("multi" in the last report: 0 when the framing holds).
-- At the stop (record 9: that many cycles): the end mark, the trace
-- closed, the clock process ends. At each heartbeat (record 11) the trace
-- is closed and opened again to append: VHDL-93 has no flush.
---------------------------------------------------------------------------
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use std.textio.all;
use work.core_probe_pkg.all;
use work.vid_probe_pkg.all;

entity tb_vplayer is
generic (CASE_FILE, MEM_FILE, TRACE_FILE, CART_FILE : string := "";  -- "": an empty case (the build's --no-run)
         MACHINE, VIDEO : natural := 0;
         NAME : string := "");
end tb_vplayer;

architecture sim of tb_vplayer is
	constant HALF : time := 4365 ps;
	constant SETTLE : natural := 2 ** 20;                 -- fault_config's SETTLE_CLKS (fault_config.vhd:95)
	constant K_RESET_N : natural := 17;
	constant K_BIT0 : natural := 8192;
	constant K_PICK : natural := K_BIT0 + SETTLE + 1024;
	constant K_RELEASE : natural := K_PICK + 64;

	-- the case (tb_core's records; 1, 2, 9 and 11 used)
	type case_t is record
		status : std_logic_vector(127 downto 0);
		cart : natural;
		stop : natural;
		heartbeat : natural;
	end record;

	impure function read_case(name : string) return case_t is
		file f : text;
		variable st : file_open_status;
		variable l : line;
		variable r : case_t;
		variable code, a, b : integer;
		variable ok : boolean;
	begin
		r.status := (others => '0'); r.cart := 0; r.stop := 0; r.heartbeat := 0;
		if name = "" then
			return r;
		end if;
		file_open(st, f, name, read_mode);
		assert st = open_ok report "tb_vplayer: cannot open CASE_FILE " & name severity failure;
		while not endfile(f) loop
			readline(f, l);
			read(l, code, ok);
			if ok then
				case code is
				when 1 => read(l, a); read(l, b);
					r.status(16 * a + 15 downto 16 * a) := std_logic_vector(to_unsigned(b, 16));
				when 2 => read(l, a); r.cart := a;
				when 9 => read(l, a); r.stop := a;
				when 11 => read(l, a); r.heartbeat := a;
				when others => null;
				end case;
			end if;
		end loop;
		file_close(f);
		return r;
	end function;

	constant CS : case_t := read_case(CASE_FILE);

	-- the $D5xx bytes (mkvid.py): the image's 2 pages, the NTSC field's 263 records, the PAL one's 313;
	-- then $FF, so a read 255 past the last record is in the array
	constant NTSC_AT : natural := 512;
	constant PAL_AT : natural := NTSC_AT + 263 * 8;
	constant MEM_LEN : natural := PAL_AT + 313 * 8;
	type mem_t is array (0 to MEM_LEN + 255) of std_logic_vector(7 downto 0);

	impure function read_cart(name : string) return mem_t is
		file f : text;
		variable st : file_open_status;
		variable l : line;
		variable r : mem_t := (others => x"FF");
		variable v, n : integer := 0;
		variable ok : boolean;
	begin
		if name = "" then
			return r;
		end if;
		file_open(st, f, name, read_mode);
		assert st = open_ok report "tb_vplayer: cannot open CART_FILE " & name severity failure;
		while not endfile(f) loop
			readline(f, l);
			loop
				read(l, v, ok);
				exit when not ok;
				r(n) := std_logic_vector(to_unsigned(v, 8));
				n := n + 1;
			end loop;
		end loop;
		file_close(f);
		assert n = MEM_LEN report "tb_vplayer: CART_FILE has " & integer'image(n) & " bytes" severity failure;
		return r;
	end function;

	constant MEM : mem_t := read_cart(CART_FILE);
	signal vid_at : natural := 0;                         -- the record (or the image's page) $D500 reads

	function machine_bits(s : std_logic_vector(127 downto 0)) return std_logic_vector is
		variable v : std_logic_vector(127 downto 0) := s;
	begin
		v(127 downto 116) := (others => '0');
		v(109 downto 107) := (others => '0');
		v(0) := '1';
		return v;
	end function;

	-- the clocks
	signal clk_mem, clk_sys, sdram_clk : std_logic := '0';
	signal running : boolean := true;

	-- Atari800.sv's and hps_io's side
	signal reset_n : std_logic := '0';
	signal status : std_logic_vector(127 downto 0) := machine_bits(CS.status);
	signal set_reset, set_pause : std_logic := '1';
	signal ps2_key : std_logic_vector(10 downto 0) := (others => '0');
	signal hps_dma_addr : std_logic_vector(25 downto 0) := (others => '0');
	signal hps_dma_req, hps_dma_read_enable : std_logic := '0';
	signal hps_dma_data_out : std_logic_vector(7 downto 0) := (others => '0');
	signal hps_dma_data_in : std_logic_vector(7 downto 0);
	signal hps_dma_ready, sdram_ready, areset : std_logic;
	signal ioctl_download, ioctl_wr : std_logic := '0';
	signal ioctl_dout : std_logic_vector(7 downto 0) := (others => '0');
	signal cart1_select : std_logic_vector(7 downto 0) := std_logic_vector(to_unsigned(CS.cart, 8));

	-- fault_config and fault_file
	signal fault_cfg, ffile_faults : std_logic_vector(319 downto 0);   -- (tb_core.vhd:166: 320 bits since the core's 7b55949)
	signal fstatus_in : std_logic_vector(127 downto 0);
	signal fstatus_set, finfo_req, xe : std_logic;
	signal finfo : std_logic_vector(7 downto 0);

	-- mister_glue
	signal pokeymax_config : std_logic_vector(38 downto 0);
	signal cpu_speed : std_logic_vector(5 downto 0);
	signal ram_size, clk_conf, tape_pwm_config : std_logic_vector(2 downto 0);
	signal os_mode_800, os_800_16k, pal : std_logic;
	signal vbxe_mode : std_logic_vector(3 downto 0);
	signal clip_sides, gtia_xcolor, sio_mode, tape_pwm_invert, interlace_enable,
	       warm_reset_menu, cold_reset_menu : std_logic;

	-- the SDRAM pins
	signal sd_ba : std_logic_vector(1 downto 0);
	signal sd_a : std_logic_vector(12 downto 0);
	signal sd_dq : std_logic_vector(15 downto 0);
	signal sd_ncs, sd_nras, sd_ncas, sd_nwe, sd_dqmh, sd_dqml, sd_cke : std_logic;
	signal peek_addr : natural := 0;
	signal peek_data : std_logic_vector(7 downto 0);

	signal sio_out, sio_cmd : std_logic;
begin
	-- $D5xx reads: core 1's lp[addr & 0xFF]
	vid_d <= MEM(vid_at + to_integer(unsigned(vid_a)));

	clocks : process
		variable k : natural := 0;
		variable sys : std_logic := '0';
	begin
		while running loop
			clk_mem <= '1'; sdram_clk <= '0';
			if k mod 2 = 0 then sys := not sys; clk_sys <= sys; end if;
			wait for HALF;
			clk_mem <= '0'; sdram_clk <= '1';
			wait for HALF;
			k := k + 1;
		end loop;
		wait;
	end process;

	glue : entity work.mister_glue
	port map (CLK => clk_sys, ARESET => areset, STATUS => status, POKEYMAX_CONFIG => pokeymax_config,
		CPU_SPEED => cpu_speed, RAM_SIZE => ram_size, OS_MODE_800 => os_mode_800, OS_800_16K => os_800_16k,
		PAL => pal, CLK_CONF => clk_conf, VBXE_MODE => vbxe_mode, CLIP_SIDES => clip_sides,
		GTIA_XCOLOR => gtia_xcolor, SIO_MODE => sio_mode, TAPE_PWM_INVERT => tape_pwm_invert,
		INTERLACE_ENABLE => interlace_enable, WARM_RESET_MENU => warm_reset_menu,
		COLD_RESET_MENU => cold_reset_menu, TAPE_PWM_CONFIG => tape_pwm_config, XE => xe);

	-- Atari800.sv:620-630
	ffile : entity work.fault_file
	port map (CLK => clk_sys, ARESET => areset, DOWNLOAD => ioctl_download, WR => ioctl_wr, DATA => ioctl_dout,
		FILE_FAULTS => ffile_faults, INFO_REQ => finfo_req, INFO => finfo);

	-- Atari800.sv:636-648
	fconfig : entity work.fault_config
	port map (CLK => clk_sys, ARESET => areset, STATUS => status, CONFIG => fault_cfg, STATUS_IN => fstatus_in,
		STATUS_SET => fstatus_set, MENU_MASK => open, FILE_FAULTS => ffile_faults, XE => xe, AUDIO_MUTE => open);

	-- Atari800.sv:653-760, the ports the bench plays (the plan's table)
	top : entity work.atari800top
	port map (
		CLK => clk_sys, CLK_SDRAM => clk_mem, RESET_N => reset_n, ARESET => areset,
		PAL => pal, CLIP_SIDES => clip_sides, GTIA_XCOLOR => gtia_xcolor,
		VGA_VS => open, VGA_HS => open, VGA_BLANK => open, VGA_PIXCE => open,
		VGA_B => open, VGA_G => open, VGA_R => open,
		interlace_enable => interlace_enable, interlace_field => open, interlace => open,
		HBLANK => open, VBLANK => open,
		POKEYMAX_CONFIG => pokeymax_config, AUDIO_L => open, AUDIO_R => open,
		SDRAM_BA => sd_ba, SDRAM_nCS => sd_ncs, SDRAM_nRAS => sd_nras, SDRAM_nCAS => sd_ncas,
		SDRAM_nWE => sd_nwe, SDRAM_DQMH => sd_dqmh, SDRAM_DQML => sd_dqml, SDRAM_CKE => sd_cke,
		SDRAM_A => sd_a, SDRAM_DQ => sd_dq,
		TURBOFREEZER_ROM_LOADED => '0', OSD_PAUSE => '0', SDRAM_READY => sdram_ready,
		HPS_DMA_ADDR => hps_dma_addr, HPS_DMA_REQ => hps_dma_req, HPS_DMA_READ_ENABLE => hps_dma_read_enable,
		HPS_DMA_DATA_OUT => hps_dma_data_out, HPS_DMA_DATA_IN => hps_dma_data_in, HPS_DMA_READY => hps_dma_ready,
		SET_RESET_IN => set_reset, SET_PAUSE_IN => set_pause,
		SET_FREEZER_IN => '1',            -- Main_MiSTer after a cold reboot (atari800.cpp:346)
		SET_RESET_RNMI_IN => '0', SET_OPTION_FORCE_IN => '0', SET_START_FORCE_IN => '0',
		SET_SPACE_FORCE_IN => '0',
		CART1_SELECT_IN => cart1_select, CART2_SELECT_IN => x"00",
		EMU_FLASH_REQUEST => open, EMU_FLASH_SLAVE => open, HOT_KEYS => open,
		UART_ADDR => "00000", UART_ENABLE => '0', UART_WR => '0', UART_DATA_WRITE => x"00", UART_DATA_READ => open,
		TAPE_DATA => x"00000000", TAPE_DATA_WR => '0', TAPE_FIFO_FULL => open, TAPE_FIFO_EMPTY => open,
		TAPE_PWM_CONFIG => tape_pwm_config, TAPE_PWM_INVERT => tape_pwm_invert, TAPE_RESET => '0',
		TAPE_ACTIVE => open,
		PS2_KEY => ps2_key,
		CPU_SPEED => cpu_speed, RAM_SIZE => ram_size, OS_MODE_800 => os_mode_800, OS_800_16K => os_800_16k,
		PBI_MODE => '0', XEX_LOADER_MODE => '0', WARM_RESET_MENU => warm_reset_menu,
		COLD_RESET_MENU => cold_reset_menu, RTC => (others => '0'), CLK_CONF => clk_conf,
		VBXE_MODE => vbxe_mode, VBXE_PALETTE_RGB => "000", VBXE_PALETTE_INDEX => x"00",
		VBXE_PALETTE_COLOR => "0000000", FAULT_CONFIG => fault_cfg,
		CPU_HALT => open,
		JOY1X => x"00", JOY1Y => x"00", JOY2X => x"00", JOY2Y => x"00",
		JOY3X => x"00", JOY3Y => x"00", JOY4X => x"00", JOY4Y => x"00",
		JOY1 => (others => '0'), JOY2 => (others => '0'), JOY3 => (others => '0'), JOY4 => (others => '0'),
		SIO_MODE => sio_mode, SIO_IN => '1', SIO_OUT => sio_out, SIO_CLKOUT => open, SIO_CLKIN => '1',
		SIO_CMD => sio_cmd, SIO_PROC => '1', SIO_MOTOR => open, SIO_IRQ => '1');

	chip : entity work.sdram_model
	generic map (MEM_FILE => MEM_FILE, FILL => 0)
	port map (CLK => sdram_clk, CKE => sd_cke, CS_N => sd_ncs, RAS_N => sd_nras, CAS_N => sd_ncas,
		WE_N => sd_nwe, DQML => sd_dqml, DQMH => sd_dqmh, BA => sd_ba, A => sd_a, DQ => sd_dq,
		PEEK_ADDR => peek_addr, PEEK_DATA => peek_data);

	main : process
		type byte_file is file of character;
		file trace : byte_file;
		variable st : file_open_status;
		variable k : natural := 0;                  -- clk_sys rising edges from time 0
		variable c : natural := 0;                  -- machine cycles from the release
		variable released : boolean := false;
		variable old_set : std_logic := '0';
		variable hb_next : natural;
		-- the cycle in hand
		variable n_acc : natural := 0;              -- its accesses
		variable refresh : boolean := false;        -- ANTIC_REFRESH_CYCLE was high in it
		variable r_addr, r_data, r_flags : natural := 0;
		variable multi, n_cpu, n_dma, n_ref, n_idle : natural := 0;
		variable at, last, fld : natural := 0;      -- the model: vid_at, the slot's last record, the field's record 0
		constant HEAD_LEN : natural := (22 + NAME'length + 7) / 8 * 8;

		function slv_nat(v : std_logic_vector) return natural is   -- (a bit that isn't '1' or 'H': 0)
			variable n : natural := 0;
		begin
			for i in v'range loop
				n := n * 2;
				if to_x01(v(i)) = '1' then n := n + 1; end if;
			end loop;
			return n;
		end function;

		function low_nat(s : std_logic) return natural is   -- a pin that is low: 1
		begin
			if s = '0' then return 1; else return 0; end if;
		end function;

		procedure put8(v : natural) is
		begin
			write(trace, character'val(v mod 256));
		end procedure;

		procedure put16(v : natural) is
		begin
			put8(v mod 256); put8(v / 256);
		end procedure;

		procedure put32(v : natural) is              -- (a natural: below 2^31, 20 minutes of cycles)
		begin
			put16(v mod 65536); put16(v / 65536);
		end procedure;

		procedure record_out(n, addr, data, flags : natural) is
		begin
			put32(n); put16(addr); put8(data); put8(flags);
		end procedure;

		procedure tick is
		begin
			wait until rising_edge(clk_sys);
			k := k + 1;
		end procedure;
	begin
		file_open(st, trace, TRACE_FILE, write_mode);
		assert st = open_ok report "tb_vplayer: cannot open TRACE_FILE " & TRACE_FILE severity failure;
		-- the header: the magic, the version, the header's length, a record's, the machine, the video,
		-- the reset hold (none: the trace starts at the release), the name and its padding
		put8(16#41#); put8(16#38#); put8(16#43#); put8(16#59#); put8(16#43#); put8(16#54#); put8(16#52#); put8(16#43#);
		put16(1); put16(HEAD_LEN); put16(8); put8(MACHINE); put8(VIDEO); put32(0); put16(NAME'length);
		for i in NAME'range loop
			put8(character'pos(NAME(i)));
		end loop;
		for i in 22 + NAME'length to HEAD_LEN - 1 loop
			put8(0);
		end loop;
		report "case: stop " & integer'image(CS.stop) & " cart " & integer'image(CS.cart)
			& " machine " & integer'image(MACHINE);
		hb_next := CS.heartbeat;

		loop
			tick;

			-- hps_io's status_set: the status takes STATUS_IN at its rising edge
			if fstatus_set = '1' and old_set = '0' then
				status <= fstatus_in;
			end if;
			old_set := fstatus_set;

			if not released then
				if k = K_RESET_N then reset_n <= '1'; end if;
				if k = K_BIT0 then status(0) <= '0'; end if;
				if k = K_PICK then
					status(127 downto 116) <= CS.status(127 downto 116);
					status(109 downto 107) <= CS.status(109 downto 107);
				end if;
				if k = K_RELEASE then
					set_reset <= '0'; set_pause <= '0';
				end if;
				if k > K_RELEASE and areset = '0' then
					released := true;
					report "R " & integer'image(k);
				end if;
			end if;

			if released then
				if probe_enable_179 = '1' then
					-- the cycle in hand ends: its record
					if n_acc > 0 then
						record_out(c, r_addr, r_data, r_flags);
					elsif refresh then
						record_out(c, 0, 16#FF#, 16#11#);            -- a read, who dma
						n_ref := n_ref + 1;
					else
						record_out(c, 16#FFFF#, 16#FF#, 16#21#);     -- a read, who idle
						n_idle := n_idle + 1;
					end if;
					c := c + 1;
					n_acc := 0; refresh := false;
					if CS.heartbeat > 0 and c >= hb_next then
						file_close(trace);
						file_open(st, trace, TRACE_FILE, append_mode);
						report "H " & integer'image(c);
						hb_next := hb_next + CS.heartbeat;
					end if;
					if c >= CS.stop then
						record_out(c, 0, 0, 16#30#);                 -- the end mark
						exit;
					end if;
				end if;
				if cyc_refresh = '1' then
					refresh := true;
				end if;
				if probe_antic_ready = '1' or probe_cpu_ready = '1' then
					n_acc := n_acc + 1;
					if n_acc = 1 then
						r_addr := slv_nat(probe_addr);
						r_flags := 2 * low_nat(cyc_s4_n) + 4 * low_nat(cyc_s5_n) + 8 * low_nat(cyc_cctl_n);
						if probe_antic_ready = '1' then
							r_flags := r_flags + 16#11#;             -- a read, who dma
							r_data := slv_nat(probe_rdata_raw);
							n_dma := n_dma + 1;
						elsif probe_write_n = '0' then
							r_data := slv_nat(probe_wdata);          -- a write, who cpu
							n_cpu := n_cpu + 1;
							if r_addr mod 8192 = 16#140A# then       -- WSYNC: the next record
								if at /= last then at := at + 8; end if;
							elsif r_addr / 256 = 16#D5# then         -- the cart model's registers
								case r_addr mod 256 is
								when 16#F0# => at := (r_data mod 2) * 256; last := at;
								when 16#F2# => fld := NTSC_AT + (r_data mod 2) * (PAL_AT - NTSC_AT);   -- bit 0: PAL's
									last := fld + 200 * 8; at := fld;
									report "VS " & integer'image(r_data) & " at " & integer'image(c);
								when 16#F4# =>
									if last = fld + 200 * 8 then
										at := last + 8;
										if fld = NTSC_AT then last := fld + 262 * 8; else last := fld + 312 * 8; end if;
									else
										at := fld; last := fld + 200 * 8;
									end if;
								when others => null;
								end case;
							end if;
							vid_at <= at;
						else
							r_flags := r_flags + 1;                  -- a read, who cpu
							r_data := slv_nat(probe_rdata_raw);
							n_cpu := n_cpu + 1;
						end if;
					else
						multi := multi + 1;
					end if;
				end if;
			end if;
		end loop;
		file_close(trace);
		report "tb_vplayer: done cycles " & integer'image(c) & " cpu " & integer'image(n_cpu)
			& " dma " & integer'image(n_dma) & " refresh " & integer'image(n_ref)
			& " idle " & integer'image(n_idle) & " multi " & integer'image(multi);
		running <= false;
		wait;
	end process;
end sim;
