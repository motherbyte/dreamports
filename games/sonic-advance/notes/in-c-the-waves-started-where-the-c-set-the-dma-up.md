# In C, the water's waves started a line early, as the C sets the H-blank DMA up before the clock reaches its store.

About: Ice Mountain Zone act 2; sonic-ice-mountain-act-2

Proof: #1889; #2621; sonic-ice-mountain-act-2

The water's interrupt sets DMA 0 up for the waves as it does a run's work, before it tells the console's clock the run whose store at 0x0804C9EC switches the channel on. When a line's H-blank came between the two, the game's hardware layer ran the channel's copy at that H-blank, one line before the console's channel starts, and frames 11565, 12278, 14220 and 15104 of `sonic-ice-mountain-act-2` differed on the lines under the water. While the console's time runs, `dma_at` in `c/src/hardware.c` now asks the clock for the channel's control at each H-blank, with the kit's `gba_clock_dma_control`, and runs the copy only once the clock holds the channel on. With it those four frames matched.
