#pragma once

#include <QMatrix3x3>
#include <QVector2D>
#include <QVector3D>
#include <glm/glm.hpp>

inline QMatrix3x3 toQMatrix(glm::dmat3 const& m) { return QMatrix3x3(&transpose(glm::mat3(m))[0][0]); }
inline QVector3D toQVec(glm::dvec3 const& v) { return QVector3D(v[0], v[1], v[2]); }
inline QVector2D toQVec(glm::dvec2 const& v) { return QVector2D(v[0], v[1]); }
