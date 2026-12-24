-- Next186 for SpecNext: the PC as a core of the FPGA framework's shell.
-- SPDX-License-Identifier: GPL-3.0-or-later
--
-- clk(0) is the clock of every shell signal but the SRAM port: 25, 50 or 75 MHz.
-- clk(1) is 25 MHz, the dot clock. clk(2) is the CPU's bus clock and clk(3) the SRAM
-- port's, which is the same or twice as fast. All come from one PLL.
--
-- One source tree serves the three boards and the two kinds of video. The rate of
-- clk(2) says which board it is: core.ini has the KS1 and direct video, and ks2.ini,
-- ks3.ini and hdmi.ini the others. The shell uses the SRAM only when clk(0) is above
-- 25 MHz.

library ieee;
use ieee.std_logic_1164.all;

use work.core_build_pkg.all;

entity core_top is
   port (
      clk    : in  std_logic_vector(CORE_CLOCKS - 1 downto 0);
      reset  : in  std_logic;

      ce_pix : out std_logic;
      R      : out std_logic_vector(7 downto 0);
      G      : out std_logic_vector(7 downto 0);
      B      : out std_logic_vector(7 downto 0);
      HSync  : out std_logic;
      VSync  : out std_logic;
      HBlank : out std_logic;
      VBlank : out std_logic;
      pix_index : out std_logic_vector(7 downto 0);

      AUDIO_L : out std_logic_vector(15 downto 0);
      AUDIO_R : out std_logic_vector(15 downto 0);
      AUDIO_S : out std_logic;

      joystick_0 : in  std_logic_vector(31 downto 0);
      joystick_1 : in  std_logic_vector(31 downto 0);
      ps2_key    : in  std_logic_vector(10 downto 0);
      keyb_row   : out std_logic_vector(7 downto 0);
      keyb_col   : in  std_logic_vector(6 downto 0);
      nmi_press  : in  std_logic;
      settings   : in  std_logic_vector(4 downto 0);

      ioctl_download : in  std_logic;
      ioctl_index    : in  std_logic_vector(7 downto 0);
      ioctl_addr     : in  std_logic_vector(26 downto 0);
      ioctl_dout     : in  std_logic_vector(7 downto 0);
      ioctl_wr       : in  std_logic;
      ioctl_wait     : out std_logic;

      sram_ready : in  std_logic;
      sram_req   : out std_logic;
      sram_we    : out std_logic;
      sram_addr  : out std_logic_vector(20 downto 0);
      sram_be    : out std_logic_vector(1 downto 0);
      sram_din   : out std_logic_vector(15 downto 0);
      sram_done  : in  std_logic;
      sram_dout  : in  std_logic_vector(15 downto 0);

      sd_grant : in  std_logic;
      sd_cs_n  : out std_logic;
      sd_sclk  : out std_logic;
      sd_mosi  : out std_logic;
      sd_miso  : in  std_logic;

      ps2_b_clk_i   : in  std_logic;
      ps2_b_dat_i   : in  std_logic;
      ps2_b_clk_low : out std_logic;
      ps2_b_dat_low : out std_logic
   );
end entity;

architecture rtl of core_top is

   function pick(c : boolean; yes, no : integer) return integer is
   begin
      if c then
         return yes;
      end if;
      return no;
   end function;

   -- 50 MHz: KS1. 75 MHz: KS2. 100 MHz: KS3, which has 4 MB of SRAM.
   constant MHZ25 : integer := CORE_CLOCK_HZ(2) / 25000000;
   constant FAST0 : boolean := CORE_CLOCK_HZ(0) > 25000000;
   constant PA    : integer := pick(MHZ25 = 4, 22, 21);

   component pc is
      generic (
         PA     : integer;
         MHZ25  : integer;
         STORE : integer
      );
      port (
         clk           : in  std_logic;
         clk_mem       : in  std_logic;
         clk_vga       : in  std_logic;
         clk_opl       : in  std_logic;
         reset         : in  std_logic;
         sram_ready    : in  std_logic;
         sram_req      : out std_logic;
         sram_we       : out std_logic;
         sram_addr     : out std_logic_vector(PA - 1 downto 1);
         sram_be       : out std_logic_vector(1 downto 0);
         sram_wdata    : out std_logic_vector(15 downto 0);
         sram_done     : in  std_logic;
         sram_rdata    : in  std_logic_vector(15 downto 0);
         key_event     : in  std_logic_vector(10 downto 0);
         mouse_clk_i   : in  std_logic;
         mouse_dat_i   : in  std_logic;
         mouse_clk_low : out std_logic;
         mouse_dat_low : out std_logic;
         sd_grant      : in  std_logic;
         sd_cs_n       : out std_logic;
         sd_sclk       : out std_logic;
         sd_mosi       : out std_logic;
         sd_miso       : in  std_logic;
         rgb           : out std_logic_vector(17 downto 0);
         number        : out std_logic_vector(7 downto 0);
         hsync         : out std_logic;
         vsync         : out std_logic;
         hblank        : out std_logic;
         vblank        : out std_logic;
         audio_l       : out std_logic_vector(15 downto 0);
         audio_r       : out std_logic_vector(15 downto 0)
      );
   end component;

   component BUFGCE is                        -- of the Artix-7
      generic (
         SIM_DEVICE : string
      );
      port (
         O  : out std_logic;
         CE : in  std_logic;
         I  : in  std_logic
      );
   end component;

   signal clk_opl : std_logic;
   signal rgb  : std_logic_vector(17 downto 0);
   signal addr : std_logic_vector(PA - 1 downto 1);

begin

   -- 50 MHz for the OPL3. The KS2 has no such clock, and its PLL no output left: there
   -- it is 75 MHz without every third pulse, and the chip's pitch is still exact.
   opl_ks1 : if MHZ25 = 2 generate
      clk_opl <= clk(2);
   end generate;
   opl_ks3 : if MHZ25 = 4 generate
      clk_opl <= clk(0);
   end generate;
   opl_ks2 : if MHZ25 = 3 generate
      signal two : std_logic_vector(1 downto 0) := "01";
   begin
      process (clk(2))
      begin
         if rising_edge(clk(2)) then
            two <= two(0) & not (two(0) and two(1));
         end if;
      end process;
      opl_gate : BUFGCE
      generic map (SIM_DEVICE => "7SERIES")
      port map (O => clk_opl, CE => two(0), I => clk(2));
   end generate;

   machine : pc
   generic map (
      PA     => PA,
      MHZ25  => MHZ25,
      STORE => pick(FAST0, 1, 0)
   )
   port map (
      clk           => clk(2),
      clk_mem       => clk(3),
      clk_vga       => clk(1),
      clk_opl       => clk_opl,
      reset         => reset,
      sram_ready    => sram_ready,
      sram_req      => sram_req,
      sram_we       => sram_we,
      sram_addr     => addr,
      sram_be       => sram_be,
      sram_wdata    => sram_din,
      sram_done     => sram_done,
      sram_rdata    => sram_dout,
      key_event     => ps2_key,
      mouse_clk_i   => ps2_b_clk_i,
      mouse_dat_i   => ps2_b_dat_i,
      mouse_clk_low => ps2_b_clk_low,
      mouse_dat_low => ps2_b_dat_low,
      sd_grant      => sd_grant,
      sd_cs_n       => sd_cs_n,
      sd_sclk       => sd_sclk,
      sd_mosi       => sd_mosi,
      sd_miso       => sd_miso,
      rgb           => rgb,
      number        => pix_index,
      hsync         => HSync,
      vsync         => VSync,
      hblank        => HBlank,
      vblank        => VBlank,
      audio_l       => AUDIO_L,
      audio_r       => AUDIO_R
   );

   process (addr)
   begin
      sram_addr <= (others => '0');
      sram_addr(PA - 2 downto 0) <= addr;
   end process;

   -- With a faster clk(0) a dot lasts two or three clocks, and the shell takes it at
   -- the end of the first.
   one_clock : if not FAST0 generate
      ce_pix <= '1';
   end generate;
   more_clocks : if FAST0 generate
      signal beat : std_logic := '0';
      signal seen : std_logic := '0';
   begin
      process (clk(1))
      begin
         if rising_edge(clk(1)) then
            beat <= not beat;
         end if;
      end process;
      process (clk(0))
      begin
         if rising_edge(clk(0)) then
            seen <= beat;
         end if;
      end process;
      ce_pix <= beat xor seen;
   end generate;

   R <= rgb(17 downto 12) & rgb(17 downto 16);
   G <= rgb(11 downto 6) & rgb(11 downto 10);
   B <= rgb(5 downto 0) & rgb(5 downto 4);
   AUDIO_S <= '1';

   -- the PC uses the event view only, and no download port
   keyb_row   <= (others => '1');
   ioctl_wait <= '0';

end architecture;
