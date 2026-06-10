/**
 * @file datatypes.h
 * @brief 公共数据类型定义
 * @author Alex (Engineer)
 * @date 2024
 */

#ifndef DATATYPES_H
#define DATATYPES_H

#include <QVariant>
#include <QList>
#include <QMap>

/**
 * @brief 记录列表类型定义
 *
 * QVariantMap 由 Qt4 在 qvariant.h 中定义（QMap<QString, QVariant>）
 * QVariantMapList 用于存储多条查询结果行
 */
typedef QList<QVariantMap> QVariantMapList;

#endif // DATATYPES_H
