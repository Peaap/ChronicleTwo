--!strict
-- Durations are measured in authored frames. Pass dt explicitly so callers
-- can use a partial last field without overshooting an endpoint.
local timing = {}

function timing.advance(value: number, speed: number, dt: number): number
    return value + speed * dt
end

function timing.damp(value: number, retention: number, dt: number): number
    return value * math.pow(retention, dt)
end

function timing.approach(value: number, target: number, rate: number, dt: number): number
    return target + timing.damp(value - target, 1 - math.clamp(rate, 0, 1), dt)
end

function timing.crossed(previous: number, current: number, cue: number): boolean
    return previous < cue and current >= cue
end

function timing.window_overlap(previous: number, current: number, first: number, last: number): number
    return math.max(0, math.min(current, last) - math.max(previous, first))
end

function timing.elapsed(previous: number, dt: number, duration: number): number
    return math.min(previous + dt, duration)
end

return table.freeze(timing)
