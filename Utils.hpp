#pragma once

#include <QMatrix3x3>
#include <QVector2D>
#include <QVector3D>
#include <glm/glm.hpp>

inline QMatrix3x3 toQMatrix(glm::mat3 const& m) { return QMatrix3x3(&transpose(m)[0][0]); }
inline glm::vec3 toVec(QVector3D const& v) { return {v.x(), v.y(), v.z()}; }
inline glm::vec2 toVec(QVector2D const& v) { return {v.x(), v.y()}; }
