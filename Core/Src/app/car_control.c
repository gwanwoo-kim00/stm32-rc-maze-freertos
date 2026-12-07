#include "car_control.h"

static void car_stop(car_control_t *car)
{ car->mode = CAR_STOPPED; car->state = CAR_IDLE; car->command = 0; }

void car_control_init(car_control_t *car)
{ *car = (car_control_t){0}; }

static uint8_t car_range_fresh(const car_range_t *range, uint32_t now)
{
    return (uint32_t)(now - range->tick) < CAR_SENSOR_MAX_AGE_MS;
}

static uint16_t car_range_cm(const car_range_t *range)
{
    return range->valid ? range->cm : CAR_FAR_CM;
}

static car_output_t car_manual_step(car_control_t *car, const car_input_t *input, uint32_t now)
{
    car_output_t out = {0, 0, now};

    switch (input->command)
    {
    case 'F': case 'B': case 'L': case 'R':
    case 'G': case 'I': case 'H': case 'J':
        car->command = input->command;
        car->command_tick = input->command_tick;
        break;
    case 'S':
        car->command = 0;
        return out;
    default:
        break;
    }

    if (!car->command) return out;
    if ((uint32_t)(now - car->command_tick) >= CAR_MANUAL_TIMEOUT_MS)
    { car->command = 0; return out; }

    switch (car->command)
    {
    case 'F': out.left = out.right = CAR_SPEED; break;
    case 'B': out.left = out.right = -CAR_SPEED; break;
    case 'L': out.left = -CAR_TURN_SPEED; out.right = CAR_TURN_SPEED; break;
    case 'R': out.left = CAR_TURN_SPEED;  out.right = -CAR_TURN_SPEED; break;
    case 'G': out.left = CAR_SPEED / 3;   out.right = CAR_SPEED; break;
    case 'I': out.left = CAR_SPEED;       out.right = CAR_SPEED / 3; break;
    case 'H': out.left = -CAR_SPEED / 3;  out.right = -CAR_SPEED; break;
    case 'J': out.left = -CAR_SPEED;      out.right = -CAR_SPEED / 3; break;
    default: break;
    }
    return out;
}

static void car_enter(car_control_t *car, car_state_t s, uint32_t now)
{ car->state = s; car->state_tick = now; }

static car_output_t car_auto_step(car_control_t *car, const car_input_t *input, uint32_t now)
{
    car_output_t out = {0, 0, now};

    for (unsigned i = 0; i < 3; i++)
        if (!car_range_fresh(&input->range[i], now)) return out;

    uint16_t front = car_range_cm(&input->range[0]);
    uint16_t left  = car_range_cm(&input->range[1]);
    uint16_t right = car_range_cm(&input->range[2]);
    uint32_t elapsed = now - car->state_tick;

    switch (car->state)
    {
    case CAR_IDLE:
    case CAR_FORWARD:
        if (front < CAR_STOP_CM || left < CAR_SIDE_STOP_CM || right < CAR_SIDE_STOP_CM)
        {
            car_enter(car, CAR_BACK, now);
            out.left = out.right = -CAR_SPEED;
        }
        else if (left < CAR_STEER_CM && left <= right)
        {
            car->state = CAR_FORWARD;
            out.left = CAR_SPEED; out.right = CAR_SPEED / 3;
        }
        else if (right < CAR_STEER_CM)
        {
            car->state = CAR_FORWARD;
            out.left = CAR_SPEED / 3; out.right = CAR_SPEED;
        }
        else
        {
            car->state = CAR_FORWARD;
            out.left = out.right = CAR_SPEED;
        }
        break;

    case CAR_BACK:
        if (elapsed < CAR_BACK_MS) { out.left = out.right = -CAR_SPEED; break; }

        car_enter(car, left >= right ? CAR_TURN_LEFT : CAR_TURN_RIGHT, now);
        break;

    case CAR_TURN_LEFT:
    case CAR_TURN_RIGHT:
        if ((elapsed >= CAR_TURN_MIN_MS && front >= CAR_CLEAR_CM &&
             left >= CAR_SIDE_STOP_CM && right >= CAR_SIDE_STOP_CM) ||
            elapsed >= CAR_TURN_MAX_MS)
        { car_enter(car, CAR_SETTLE, now); break; }
        out.left  = car->state == CAR_TURN_LEFT ? -CAR_TURN_SPEED : CAR_TURN_SPEED;
        out.right = -out.left;
        break;

    case CAR_SETTLE:
        if (elapsed >= CAR_SETTLE_MS) car->state = CAR_IDLE;
        break;
    }
    return out;
}

car_output_t car_control_step(car_control_t *car, const car_input_t *input, uint32_t now)
{
    car_output_t out = {0, 0, now};

    if (input->stop) { car_stop(car); return out; }
    if (input->mode_request)
    {
        car_stop(car);
        car->mode = input->mode_request == 1 ? CAR_AUTO : CAR_MANUAL;
        car->state_tick = now;
        return out;
    }

    switch (car->mode)
    {
    case CAR_MANUAL: return car_manual_step(car, input, now);
    case CAR_AUTO:   return car_auto_step(car, input, now);
    default:         return out;
    }
}
