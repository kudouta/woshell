/**
 * @file complete.h
 * @brief 名前の補完 (候補を 1 つずつ渡して、共通する所まで求める)
 */
#ifndef COMPLETE_H
#define COMPLETE_H

/** 補完できる名前の最大の長さ */
#define COMPLETE_MAX (31)

/** 補完の途中の状態 */
struct complete {
    const char *prefix;                 /**< 打ってある文字 (len 文字。0 で終わらなくてよい) */
    int len;                            /**< prefix の長さ */
    int count;                          /**< 当てはまった候補の数 */
    char common[COMPLETE_MAX + 1];      /**< 候補に共通する先頭の部分 */
};

/** @brief 補完を始める */
void complete_start(struct complete *c, const char *prefix, int len);

/**
 * @brief 候補を 1 つ渡す
 * @return prefix で始まる名前なら 1
 */
int complete_add(struct complete *c, const char *name);

/**
 * @brief 行の中で、カーソルの前にある名前の始まりを探す
 * @param line 行
 * @param pos  カーソルの位置
 * @return 名前の始まり。名前がない、数の途中、または文字列の中なら -1
 */
int complete_word(const char *line, int pos);

#endif
