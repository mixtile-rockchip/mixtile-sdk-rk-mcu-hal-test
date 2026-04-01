/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * Copyright (c) 2021 Rockchip Electronics Co., Ltd.
 */

#include "hal_bsp.h"
#include "hal_base.h"
#include "unity.h"
#include "unity_fixture.h"

#if defined(HAL_RKMESH_BC_MODULE_ENABLED) && defined(UNITY_HAL_RKMESH_BC)
/*************************** RKMESH_BC DRIVER ****************************/
#define PATTERN_0                   (0x55aa00ff)
#define PATTERN_1                   (0x33cc6699)
#define NODE_CNT                    8
#define RKNN_CACHEABLE_CBUF_BASE(n) (0x0028000000UL | HAL_BIT(34) | (((uint64_t)n << 30)))
#define RKNN_UNCACHE_CBUF_BASE(n)   (0x0804000000UL | HAL_BIT(34) | (((uint64_t)n << 30)))

/*************************** RKMESH_BC TEST ****************************/
TEST_GROUP(HAL_RKMESH_BC);

TEST_SETUP(HAL_RKMESH_BC){
}

TEST_TEAR_DOWN(HAL_RKMESH_BC){
}

/* RKMESH_BC test case 0 */
TEST(HAL_RKMESH_BC, Rkmesh_bc_SimpleTest){
    unsigned long bcAddr;
    uint32_t node;
    uint32_t ret = 0;

    HAL_DBG("\n");
    HAL_DBG("%s\n", __func__);
    /** write all note's cbuf[0] to 0x0 */
    for (node = 0; node < NODE_CNT; node++) {
        WRITE_REG(*(uint32_t *)RKNN_CACHEABLE_CBUF_BASE(node), 0);
    }
    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)RKNN_CACHEABLE_CBUF_BASE(node)) != 0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "cbuf[0] write and check fail");

    /** broadcast write to PATTERN_0 */
    HAL_DBG("broadcast write to PATTERN_0\n");
    for (node = 0; node < NODE_CNT; node++) {
        HAL_RKMESH_BC_Disable(node);
    }
    HAL_RKMESH_BC_SetAllNodeOffset(0);
    HAL_RKMESH_BC_Enable(5, 0xFF);
    bcAddr = HAL_RKMESH_BC_TO_BCAST_ADDR(RKNN_CACHEABLE_CBUF_BASE(0));
    WRITE_REG(*(uint32_t *)bcAddr, PATTERN_0);
    HAL_RKMESH_BC_Disable(5);

    /** check broadcast result */
    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)RKNN_CACHEABLE_CBUF_BASE(node)) != 0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "broadcast cover cache cbuf data");

    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)RKNN_UNCACHE_CBUF_BASE(node)) != PATTERN_0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "broadcast fail");

    for (node = 0; node < NODE_CNT; node++) {
        HAL_DCACHE_InvalidateByRange(RKNN_CACHEABLE_CBUF_BASE(node), 4);
    }
    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)RKNN_CACHEABLE_CBUF_BASE(node)) != PATTERN_0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "dcache invalid, read cbuf != PATTERN_0");

    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)RKNN_UNCACHE_CBUF_BASE(node)) != PATTERN_0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "dcache invalid change uncacheable cbuf");
    HAL_DBG("test PASS\n");
}

/* RKMESH_BC test case 1 */
TEST(HAL_RKMESH_BC, Rkmesh_bc_OffsetTest){
    unsigned long bcAddr;
    uint32_t node;
    uint32_t val;
    uint32_t ret = 0;

    HAL_DBG("\n");
    HAL_DBG("%s\n", __func__);
    /** write all note's cbuf[0] and cbuf[(node+1)*4096] to 0x0 */
    for (node = 0; node < NODE_CNT; node++) {
        HAL_DCACHE_InvalidateByRange(RKNN_CACHEABLE_CBUF_BASE(node), 4);
    }
    for (node = 0; node < NODE_CNT; node++) {
        WRITE_REG(*(uint32_t *)RKNN_UNCACHE_CBUF_BASE(node), 0);
    }
    for (node = 0; node < NODE_CNT; node++) {
        WRITE_REG(*(uint32_t *)(RKNN_UNCACHE_CBUF_BASE(node) + (node + 1) * 4096UL), 0);
    }
    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)RKNN_CACHEABLE_CBUF_BASE(node)) != 0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "cbuf[0] write and check fail");

    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)(RKNN_CACHEABLE_CBUF_BASE(node) + ((node + 1) * 4096UL))) != 0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "cbuf[(node+1)*4096] check fail");

    /** broadcast write to PATTERN_1 at (node+1)*4KB offset */
    HAL_DBG("broadcast write to offset (n+1)*4096\n");
    for (node = 0; node < NODE_CNT; node++) {
        HAL_RKMESH_BC_Disable(node);
    }
    for (node = 0; node < NODE_CNT; node++) {
        HAL_RKMESH_BC_SetNodeOffset(node, node + 1);
    }
    HAL_RKMESH_BC_Enable(5, 0xff);
    /**
     * zbc: bc_addr_offset can not apply to address[35]=1,
     * because address[35]=1 means device address,
     * device address is considered not to require offset
     */
    bcAddr = HAL_RKMESH_BC_TO_BCAST_ADDR(RKNN_CACHEABLE_CBUF_BASE(0));
    WRITE_REG(*(uint32_t *)bcAddr, PATTERN_1);
    HAL_RKMESH_BC_Disable(5);

    /** check broadcast result */
    for (node = 0; node < NODE_CNT; node++) {
        HAL_DCACHE_InvalidateByRange(RKNN_CACHEABLE_CBUF_BASE(node), 4);
        HAL_DCACHE_InvalidateByRange(RKNN_CACHEABLE_CBUF_BASE(node) + ((node + 1) * 4096UL), 4);
    }
    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)RKNN_CACHEABLE_CBUF_BASE(node)) != 0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "offset not effect,data at cacheable cbuf[0]");

    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)RKNN_UNCACHE_CBUF_BASE(node)) != 0) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "offset not effect,data at uncacheable cbuf[0]");

    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)(RKNN_CACHEABLE_CBUF_BASE(node) + ((node + 1) * 4096UL))) != PATTERN_1) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "offset not effect,cacheable cbuf[(node+1)*4096] data error");

    for (node = 0; node < NODE_CNT; node++) {
        if (READ_REG(*(uint32_t *)(RKNN_UNCACHE_CBUF_BASE(node) + ((node + 1) * 4096UL))) != PATTERN_1) {
            ret = -1;
        }
    }
    TEST_ASSERT_MESSAGE(ret == 0, "offset not effect,uncacheable cbuf[(node+1)*4096] data error");
    HAL_DBG("test PASS\n");
}

TEST_GROUP_RUNNER(HAL_RKMESH_BC){
    RUN_TEST_CASE(HAL_RKMESH_BC, Rkmesh_bc_SimpleTest);
    RUN_TEST_CASE(HAL_RKMESH_BC, Rkmesh_bc_OffsetTest);
}

#endif
