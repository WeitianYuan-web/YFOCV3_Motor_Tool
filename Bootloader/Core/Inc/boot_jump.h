/**
 * @file    boot_jump.h
 * @brief   校验应用区向量表并跳转至应用程序
 */
#ifndef BOOT_JUMP_H
#define BOOT_JUMP_H

#ifdef __cplusplus
extern "C" {
#endif

int Boot_AppImageLooksValid(void);
void Boot_JumpToApplication(void);

#ifdef __cplusplus
}
#endif

#endif /* BOOT_JUMP_H */
