// SPDX-License-Identifier: GPL-2.0-or-later
// The turning ring of the pointer, for "please wait"
import QtQuick
import QtQuick.Shapes

Item {
    id: ring
    property color color: "#23b5ac"
    implicitWidth: 16
    height: width
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: "transparent"
            fillRule: ShapePath.OddEvenFill
            fillGradient: ConicalGradient {
                centerX: ring.width / 2; centerY: ring.width / 2
                GradientStop { position: 0; color: "white" }
                GradientStop { position: .25; color: ring.color }
                GradientStop { position: .6; color: Qt.darker(ring.color, 1.25) }
                GradientStop { position: .85; color: Qt.lighter(ring.color, 1.5) }
                GradientStop { position: 1; color: "white" }
            }
            PathAngleArc { centerX: ring.width / 2; centerY: ring.width / 2; radiusX: ring.width / 2; radiusY: radiusX; startAngle: 0; sweepAngle: 360 }
            PathAngleArc { centerX: ring.width / 2; centerY: ring.width / 2; radiusX: ring.width * .29; radiusY: radiusX; startAngle: 0; sweepAngle: 360 }
        }
        RotationAnimator on rotation { running: ring.visible; from: 0; to: 360; duration: 1100; loops: Animation.Infinite }
    }
}
