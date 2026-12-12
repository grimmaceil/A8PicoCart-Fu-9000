import { SimulationClock } from './clock/simulation-clock.js';
import { RP2040 } from './rp2040.js';
export class Simulator {
    constructor(clock = new SimulationClock()) {
        this.clock = clock;
        this.executeTimer = null;
        this.stopped = true;
        this.core1Lag = 0;
        this.rp2040 = new RP2040(clock);
        this.rp2040.onBreak = () => this.stop();
    }
    execute() {
        const { rp2040, clock } = this;
        this.executeTimer = null;
        this.stopped = false;
        const cycleNanos = 1e9 / 125000000; // 125 MHz
        // (spike) two cores: the clock follows core 0; core 1 runs whenever it is behind core 0 (core1Lag < 0), or
        // alone (with the clock) while core 0 waits. Each access knows its core by rp2040.isCore0Running.
        const { core0, core1 } = rp2040;
        for (let i = 0; i < 1000000 && !this.stopped; i++) {
            const c1Runs = !rp2040.core1InReset && !core1.waiting;
            if (!c1Runs)
                this.core1Lag = 0;
            if (c1Runs && (core0.waiting || this.core1Lag < 0)) {
                rp2040.isCore0Running = false;
                const cycles = core1.executeInstruction();
                rp2040.isCore0Running = true;
                if (core0.waiting)
                    clock.tick(cycles * cycleNanos);
                else
                    this.core1Lag += cycles;
            }
            else if (core0.waiting) {
                const { nanosToNextAlarm } = clock;
                clock.tick(nanosToNextAlarm);
                i += nanosToNextAlarm / cycleNanos;
            }
            else {
                const cycles = core0.executeInstruction();
                clock.tick(cycles * cycleNanos);
                this.core1Lag -= cycles;
            }
        }
        if (!this.stopped) {
            this.executeTimer = setTimeout(() => this.execute(), 0);
        }
    }
    stop() {
        this.stopped = true;
        if (this.executeTimer != null) {
            clearTimeout(this.executeTimer);
            this.executeTimer = null;
        }
    }
    get executing() {
        return !this.stopped;
    }
}
