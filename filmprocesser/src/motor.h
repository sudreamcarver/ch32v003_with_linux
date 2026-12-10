#ifndef MOTOR_H
#define MOTOR_H

#include <stdint.h>

typedef enum
{
    MOTOR_CMD_STOP = 0,
    MOTOR_CMD_RUN_FWD,
    MOTOR_CMD_RUN_REV,
    MOTOR_CMD_BRAKE,
} MotorCommand;

void motor_init (void);
void motor_apply_command (MotorCommand cmd, uint8_t speed_percent);

#endif
