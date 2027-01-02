# Using the ASC

English | [日本語](ASC.ja.md)

This is a guide to playing sound with the ASC (Apple Sound Chip), the sound chip of the SE/30. The list of registers, the meaning of each bit, how they were investigated and the evidence are in the "ASC" section of [HARDWARE.md](HARDWARE.md). This guide uses those facts to explain what to do and in what order.

The sample code can be used as it is in a program that runs without an operating system. The address of the ASC is `$50F1 4000`.

```c
#include <stdint.h>

#define ASC ((volatile uint8_t *)0x50F14000)
```

## Which mode to use

The ASC has two modes that produce sound in different ways.

| | FIFO (`$801` = 1) | Wavetable (`$801` = 2) |
|---|---|---|
| How sound is made | The CPU writes samples one by one | The CPU writes one cycle of a waveform, and the ASC reads it over and over |
| Good for | Recorded sound, sound synthesized by the CPU | Music and sound effects that combine up to 4 simple waveforms |
| CPU work while playing | A refill at least about every 23ms | Only when changing pitch or loudness |
| Sounds at the same time | Any number, if the CPU adds them | 4 voices |
| Used by | `wav` and `beep` in woshell (`asc.c`, `pcm.c`) | Nothing in woshell |

For recorded sound, use the FIFO. The two modes share the same RAM, so they cannot be used at the same time.

## Playing with the FIFO

### The shortest example

This plays 8-bit unsigned samples in RAM (center value `$80`) in mono at 22,254.5Hz. It uses no interrupts, and does not return until shortly before the sound ends.

```c
void fifo_play(const uint8_t *p, uint32_t n)
{
    ASC[0x801] = 1;                     /* FIFO mode */
    ASC[0x807] = 0;                     /* 22,254.5Hz */
    ASC[0x806] = 5 << 5;                /* volume 5 (0-7) */
    ASC[0x803] = 0x80;                  /* empty the FIFO */
    ASC[0x803] = 0x00;

    uint32_t chunk = 1024;              /* fill the FIFO first */
    while (n) {
        if (chunk > n)
            chunk = n;
        n -= chunk;
        while (chunk--)
            ASC[0x000] = *p++;          /* appended to FIFO A */
        (void)ASC[0x804];               /* clear bits set while writing */
        if (!n)
            break;
        while (!(ASC[0x804] & 0x01))    /* wait until fewer than 512 are left */
            ;
        chunk = 512;
    }
}
```

There are three rules to follow.

1. **Set the volume yourself.** With the value left by the ROM after the startup sound, you may hear nothing.
2. **Read `$804` after you have finished writing samples.** Bit 0 can also be set when the FIFO is emptied with `$803`, and when writing takes the count above 512. If you do not clear it by reading, the next wait ends at once, and the samples written in excess are discarded.
3. **Do not stop right after writing the last sample.** Up to 1024 samples (about 46ms) are still in the FIFO. No bit of `$804` is set when the FIFO has played to the end and is empty, so wait by time.

### Refilling in an interrupt

To play while doing other work, refill in an interrupt. There are two interrupts you can use.

| Interrupt | Characteristics |
|---|---|
| Vertical sync (CA1 of VIA2, about every 16.7ms) | Can be shared with other work. You calculate how much is left in the FIFO yourself. woshell does it this way |
| ASC (CB1 of VIA2) | Arrives when fewer than 512 are left. Nothing to calculate, but if you read `$804` at the wrong point, the next interrupt never arrives |

#### Refilling at vertical sync (as in woshell)

At 22,254.5Hz, about 370 samples are played between vertical syncs. The FIFO holds 1024 samples, so refilling every time is enough.

1. Measure the time since the last refill, calculate how many samples were played, and work out how many are left in the FIFO. Timer 2 of VIA1 runs at 783,360Hz, so the length of one sample is:

   | `$807` | Sample rate | Length of one sample (timer counts) |
   |---|---|---|
   | 0 | 22,254.5Hz | 176 ÷ 5 = 35.2 |
   | 2 | 22,050Hz | 26112 ÷ 735 = about 35.5 |

2. Correct the calculation with bit 0 of `$804`. The clock for `$807` = 2 comes from a different crystal than the timer's clock, so the calculation drifts little by little over a long sound.
3. Write enough samples to bring the count after the refill to 882.
4. After writing, read `$804` to clear the bits.

882 is 512 + 370. At the next vertical sync, the count is then right around 512. If bit 0 is set, the FIFO drained faster than calculated; if not, slower.

The code is `asc_poll` in [asc.c](asc.c). With this method, a 60-second WAV played without gaps on real hardware (2027-01-01). The longest time taken by one refill was:

| Sound | Time |
|---|---|
| 22,050Hz, 8-bit, mono | 1.4ms |
| 22,050Hz, 16-bit, stereo | 2.5ms |
| 44,100Hz, 16-bit, stereo (converted to 22,050Hz on the fly) | 4.3ms |

#### Refilling in the ASC interrupt

The order inside the interrupt is: **refill, then read `$804`**. While a bit remains set in `$804`, the interrupt line stays low and the next interrupt does not arrive. If you read first, a bit set during the refill can remain. See "Interrupts" in HARDWARE.md for details.

Adding 256 samples at a time gives about 87 interrupts per second at 22,254.5Hz. No interrupt arrives when the FIFO has played to the end and is empty. To play again, start by filling the FIFO.

### Converting recorded sound

The ASC accepts only 8-bit unsigned samples. Convert other formats before writing ([pcm.c](pcm.c)).

| Original format | How to convert |
|---|---|
| 16-bit, 24-bit | Take the top 8 bits and XOR with `$80` (signed to unsigned) |
| 22,050Hz | Write as it is, with `$807` = 2 |
| 11,025Hz | With `$807` = 2, write each sample twice |
| 44,100Hz | With `$807` = 2, write the average of each pair of samples |
| Others | With `$807` = 0, advance the position in the source by "original rate ÷ 22,254.5" per sample |

If you just write every other sample of a 44,100Hz sound, high frequencies turn into noise. Averaging reduces this.

With `$807` = 3, you can play at 44,100Hz as it is. However, about 740 samples are used up between vertical syncs, which leaves little margin with a 1024-sample FIFO. woshell does not use it.

### Playing in stereo

Writing `$02` to `$802` sends FIFO A to the right and FIFO B to the left. Write the right samples to `$000` and the left samples to `$400`, the same number of each.

- **When switching from mono, empty the FIFOs with `$803`.** FIFO B does not drain in mono. If anything written to it is still there, left and right will be out of step.
- **When going back to mono, restore the original value of `$802`.** The ROM leaves `$80`.
- The internal speaker plays left and right mixed together. To hear them separately, use the sound output on the back.

### Stopping

| What you want | How |
|---|---|
| Stop at once | Write `$80` then `$00` to `$803` to empty the FIFO. The output becomes `$80` (silence) |
| Pause | Set `$801` to 0. Setting it back to 1 continues from where it stopped |
| End naturally | Keep writing `$80` after the last sample, or just let the FIFO run empty |

With any of these, a sudden stop in the middle of a swing makes a click. Fading the amplitude to 0 over the last 10ms or so makes it unnoticeable (`beep.c`).

## Playing with wavetables

### The shortest example

This writes one cycle of a waveform (512 values) to the four voices and plays a chord.

```c
/* Write the increment of voice n, high byte first. A larger value gives a higher pitch; 0 stops it */
void wave_step(int n, uint32_t step)
{
    for (int i = 0; i < 4; i++)
        ASC[0x814 + 8 * n + i] = (uint8_t)(step >> (24 - 8 * i));
}

/* Get the increment from a frequency in Hz (when $807 = 0). hz x 2^24 / 22254.5 */
uint32_t wave_hz(uint32_t hz)
{
    return (uint32_t)((uint64_t)hz * 33554432u / 44509u);
}

/* wave = one cycle of a waveform (512 values, -31 to 31) */
void wave_chord(const int8_t *wave)
{
    static const uint16_t hz[4] = { 262, 330, 392, 523 };   /* C E G C */

    ASC[0x801] = 0;                     /* stop while setting up */
    ASC[0x805] = 0;                     /* clear the bit that stops the output */
    ASC[0x806] = 5 << 5;                /* volume 5 */
    ASC[0x807] = 0;                     /* 22,254.5Hz */
    for (int n = 0; n < 4; n++) {
        for (int i = 0; i < 4; i++)
            ASC[0x810 + 8 * n + i] = 0; /* phase */
        for (int i = 0; i < 512; i++)
            ASC[0x200 * n + i] = (uint8_t)(0x20 + wave[i]);
        wave_step(n, wave_hz(hz[n]));
    }
    ASC[0x801] = 2;                     /* the sound starts */
}
```

Once it starts, it keeps playing without any work by the CPU. To stop it, set `$801` to 0.

Always write the center value (here `$20`) to the tables of unused voices too. The ROM plays the startup sound in this mode, so the tables and `$810`-`$82F` still hold the values from that time.

### Choosing the table values

The ASC simply adds the table values of the four voices and outputs only the low 8 bits of the sum. If the sum goes out of range, it wraps around to the other end and the sound distorts. So make the center value and amplitude of the tables smaller to suit the number of voices added.

| | Voices added | Center value of the table | Suggested amplitude per voice |
|---|---|---|---|
| Mono | 4 | `$20` | ±31 |
| Stereo (`$802` = `$02`) | Right 2 (voices 0 and 1), left 2 (voices 2 and 3) | `$40` | ±63 |

Do not change the center value even if only one voice plays: the center values of all four must add up to exactly `$80`.

### Changing the pitch

Rewriting the increment changes the pitch at once.

```
increment = frequency × 2^24 ÷ sample rate
```

For 440Hz with `$807` = 0, the increment is `$00050FBB`. To go up a semitone, multiply it by 1.0595 (the 12th root of 2).

### Changing the loudness

No volume register for individual voices has been found. To change the loudness, rewrite the table with a different amplitude. An easy way is to prepare tables with different amplitudes in advance and, in the vertical sync interrupt, copy only those of the voices that changed. Copying 512 bytes takes about 0.4ms per voice.

The overall volume can be changed with `$806`.

### Reducing noise

This mode does not interpolate between neighboring table values, which adds a hiss. It is most noticeable with waveforms that change abruptly, such as sawtooth and square waves. Smooth waveforms with limited harmonics reduce it. Lowering the amplitude or raising the sample rate to 44,100Hz makes almost no difference.

### Knowing when a table has been played through

If you write 1 to bits 0-3 of `$805`, each one becomes 0 when that voice has gone through its table. To check while playing, read this value. Setting bit 7 to 1 as well gives you an interrupt, but there is no sound during that time.

## Common mistakes

| Mistake | What happens |
|---|---|
| Setting bit 6 of `$80F` to 1 | The CPU's memory accesses break, causing a bus error or a hang. **Never write it** |
| Writing 1 to `$807` | The sample clock stops and sound does not play properly |
| Reading `$804` before refilling | The ASC interrupt may arrive only once and then stop |
| Writing when the FIFO is full | The excess is discarded, so the sound becomes shorter or garbled |
| Not setting the volume | There may be no sound |
| Using `$80` as the center value of wavetables | The sum of the four voices wraps around and the sound distorts |

## Trying it in MAME

MAME's ASC differs from the real one in places. Make the final check of pitch and gaps on real hardware.

- The volume (`$806`) has no effect
- The sample rate is about 22,257Hz whatever `$807` is. If you base the refill amount on `$807` = 2, it falls short and noise gets in
- In FIFO mono mode, sound comes from only one channel
- In wavetable stereo mode, the same sound comes from left and right

## What has been tested

- Refilling at vertical sync and converting recorded sound: tested on real hardware as `wav` in woshell (2027-01-01)
- Choosing table values, the increment formula and changing the loudness: tested on real hardware with a program that plays a four-voice song (ascwave) (2026-12-13)
- The two "shortest example" programs: taken out of this document (the Japanese version, which differs only in comments), compiled unchanged, and confirmed in MAME to play the right pitch and length (2027-01-01). They have not been run on real hardware in this form
