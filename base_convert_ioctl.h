#ifndef BASE_CONVERT_IOCTL_H
#define BASE_CONVERT_IOCTL_H

#include <linux/ioctl.h>

/*
 * Magic number cho bộ lệnh ioctl của driver
 * Chỉ cần chọn 1 ký tự bất kỳ, miễn không tự mâu thuẫn trong project
 */
#define BASE_MAGIC 'k'

/*
 * IOCTL_SET_FROM_BASE:
 * User app gửi vào 1 số nguyên biểu diễn hệ cơ số nguồn
 * Ví dụ: 2, 8, 10, 16
 */
#define IOCTL_SET_FROM_BASE   _IOW(BASE_MAGIC, 1, int)

/*
 * IOCTL_SET_TO_BASE:
 * User app gửi vào 1 số nguyên biểu diễn hệ cơ số đích
 */
#define IOCTL_SET_TO_BASE     _IOW(BASE_MAGIC, 2, int)

/*
 * IOCTL_GET_CONVERT_CNT:
 * Driver trả ra số lần chuyển đổi thành công
 */
#define IOCTL_GET_CONVERT_CNT _IOR(BASE_MAGIC, 3, int)

/*
 * IOCTL_RESET_STATS:
 * Reset bộ đếm thống kê về 0
 */
#define IOCTL_RESET_STATS     _IO(BASE_MAGIC, 4)

#endif