import QtQuick
import Solara

/** 纯 Canvas 绘制的矢量图标，避免依赖字体字形 */
Item {
    id: root

    property string kind: "play"
    property color tint: Theme.text
    property real size: 22
    property bool filled: false

    implicitWidth: size
    implicitHeight: size

    onKindChanged: canvas.requestPaint()
    onTintChanged: canvas.requestPaint()
    onSizeChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent

        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            var w = width, h = height;
            ctx.fillStyle = root.tint;
            ctx.strokeStyle = root.tint;
            ctx.lineWidth = Math.max(1.6, root.size * 0.085);
            ctx.lineCap = "round";
            ctx.lineJoin = "round";

            switch (root.kind) {
            case "play":
                ctx.beginPath();
                ctx.moveTo(w * 0.34, h * 0.22);
                ctx.lineTo(w * 0.79, h * 0.5);
                ctx.lineTo(w * 0.34, h * 0.78);
                ctx.closePath();
                ctx.fill();
                break;

            case "pause":
                ctx.fillRect(w * 0.30, h * 0.24, w * 0.14, h * 0.52);
                ctx.fillRect(w * 0.56, h * 0.24, w * 0.14, h * 0.52);
                break;

            case "prev":
                ctx.fillRect(w * 0.22, h * 0.26, w * 0.09, h * 0.48);
                ctx.beginPath();
                ctx.moveTo(w * 0.76, h * 0.24);
                ctx.lineTo(w * 0.36, h * 0.5);
                ctx.lineTo(w * 0.76, h * 0.76);
                ctx.closePath();
                ctx.fill();
                break;

            case "next":
                ctx.fillRect(w * 0.69, h * 0.26, w * 0.09, h * 0.48);
                ctx.beginPath();
                ctx.moveTo(w * 0.24, h * 0.24);
                ctx.lineTo(w * 0.64, h * 0.5);
                ctx.lineTo(w * 0.24, h * 0.76);
                ctx.closePath();
                ctx.fill();
                break;

            case "list":
                for (var i = 0; i < 3; i++) {
                    ctx.beginPath();
                    ctx.arc(w * 0.24, h * (0.3 + i * 0.2), w * 0.045, 0, Math.PI * 2);
                    ctx.fill();
                    ctx.fillRect(w * 0.36, h * (0.3 + i * 0.2) - h * 0.028, w * 0.42, h * 0.056);
                }
                break;

            case "search":
                ctx.beginPath();
                ctx.arc(w * 0.44, h * 0.44, w * 0.24, 0, Math.PI * 2);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.62, h * 0.62);
                ctx.lineTo(w * 0.82, h * 0.82);
                ctx.stroke();
                break;

            case "back":
                ctx.beginPath();
                ctx.moveTo(w * 0.62, h * 0.24);
                ctx.lineTo(w * 0.34, h * 0.5);
                ctx.lineTo(w * 0.62, h * 0.76);
                ctx.stroke();
                break;

            case "heart":
                ctx.beginPath();
                ctx.moveTo(w * 0.5, h * 0.82);
                ctx.bezierCurveTo(w * 0.02, h * 0.52, w * 0.12, h * 0.12, w * 0.5, h * 0.34);
                ctx.bezierCurveTo(w * 0.88, h * 0.12, w * 0.98, h * 0.52, w * 0.5, h * 0.82);
                ctx.closePath();
                if (root.filled)
                    ctx.fill();
                else
                    ctx.stroke();
                break;

            case "close":
                ctx.beginPath();
                ctx.moveTo(w * 0.28, h * 0.28);
                ctx.lineTo(w * 0.72, h * 0.72);
                ctx.moveTo(w * 0.72, h * 0.28);
                ctx.lineTo(w * 0.28, h * 0.72);
                ctx.stroke();
                break;

            case "trash":
                /* 垃圾桶：桶身 + 盖 + 提手 + 两条竖线 */
                ctx.beginPath();
                ctx.moveTo(w * 0.32, h * 0.34);
                ctx.lineTo(w * 0.68, h * 0.34);
                ctx.lineTo(w * 0.63, h * 0.80);
                ctx.lineTo(w * 0.37, h * 0.80);
                ctx.closePath();
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.24, h * 0.30);
                ctx.lineTo(w * 0.76, h * 0.30);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.42, h * 0.30);
                ctx.lineTo(w * 0.44, h * 0.20);
                ctx.lineTo(w * 0.56, h * 0.20);
                ctx.lineTo(w * 0.58, h * 0.30);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.45, h * 0.44);
                ctx.lineTo(w * 0.46, h * 0.69);
                ctx.moveTo(w * 0.55, h * 0.44);
                ctx.lineTo(w * 0.54, h * 0.69);
                ctx.stroke();
                break;

            case "lyrics":
                ctx.fillRect(w * 0.22, h * 0.28, w * 0.56, h * 0.075);
                ctx.fillRect(w * 0.30, h * 0.46, w * 0.48, h * 0.075);
                ctx.fillRect(w * 0.22, h * 0.64, w * 0.34, h * 0.075);
                break;

            case "upload":
                ctx.beginPath();
                ctx.moveTo(w * 0.5, h * 0.2);
                ctx.lineTo(w * 0.5, h * 0.62);
                ctx.moveTo(w * 0.34, h * 0.46);
                ctx.lineTo(w * 0.5, h * 0.3);
                ctx.lineTo(w * 0.66, h * 0.46);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.24, h * 0.72);
                ctx.lineTo(w * 0.24, h * 0.82);
                ctx.lineTo(w * 0.76, h * 0.82);
                ctx.lineTo(w * 0.76, h * 0.72);
                ctx.stroke();
                break;

            case "download":
                ctx.beginPath();
                ctx.moveTo(w * 0.5, h * 0.22);
                ctx.lineTo(w * 0.5, h * 0.62);
                ctx.moveTo(w * 0.34, h * 0.48);
                ctx.lineTo(w * 0.5, h * 0.64);
                ctx.lineTo(w * 0.66, h * 0.48);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.24, h * 0.72);
                ctx.lineTo(w * 0.24, h * 0.82);
                ctx.lineTo(w * 0.76, h * 0.82);
                ctx.lineTo(w * 0.76, h * 0.72);
                ctx.stroke();
                break;

            case "check":
                ctx.beginPath();
                ctx.moveTo(w * 0.24, h * 0.52);
                ctx.lineTo(w * 0.44, h * 0.72);
                ctx.lineTo(w * 0.78, h * 0.3);
                ctx.stroke();
                break;

            case "chevron":
                ctx.beginPath();
                ctx.moveTo(w * 0.26, h * 0.4);
                ctx.lineTo(w * 0.5, h * 0.64);
                ctx.lineTo(w * 0.74, h * 0.4);
                ctx.stroke();
                break;

            case "gear":
                ctx.beginPath();
                ctx.arc(w * 0.5, h * 0.5, w * 0.16, 0, Math.PI * 2);
                ctx.stroke();
                for (var g = 0; g < 8; g++) {
                    var a = g * Math.PI / 4;
                    ctx.beginPath();
                    ctx.moveTo(w * 0.5 + Math.cos(a) * w * 0.24, h * 0.5 + Math.sin(a) * h * 0.24);
                    ctx.lineTo(w * 0.5 + Math.cos(a) * w * 0.34, h * 0.5 + Math.sin(a) * h * 0.34);
                    ctx.stroke();
                }
                break;

            case "note":
                /* 单个八分音符：实心符头 + 符干 + 符尾 */
                ctx.beginPath();
                ctx.ellipse(w * 0.34, h * 0.72, w * 0.16, w * 0.12, -0.35, 0, Math.PI * 2);
                ctx.fill();
                ctx.beginPath();
                ctx.moveTo(w * 0.485, h * 0.71);
                ctx.lineTo(w * 0.485, h * 0.22);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.485, h * 0.22);
                ctx.bezierCurveTo(w * 0.62, h * 0.24, w * 0.70, h * 0.34, w * 0.66, h * 0.48);
                ctx.stroke();
                break;

            case "person":
                ctx.beginPath();
                ctx.arc(w * 0.5, h * 0.36, w * 0.17, 0, Math.PI * 2);
                if (root.filled)
                    ctx.fill();
                else
                    ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.22, h * 0.82);
                ctx.bezierCurveTo(w * 0.26, h * 0.60, w * 0.74, h * 0.60, w * 0.78, h * 0.82);
                ctx.stroke();
                break;

            case "menu":
                /* 三横杠（汉堡菜单） */
                for (var m = 0; m < 3; m++) {
                    ctx.beginPath();
                    ctx.moveTo(w * 0.24, h * (0.32 + m * 0.18));
                    ctx.lineTo(w * 0.76, h * (0.32 + m * 0.18));
                    ctx.stroke();
                }
                break;

            case "home":
                ctx.beginPath();
                ctx.moveTo(w * 0.20, h * 0.48);
                ctx.lineTo(w * 0.5, h * 0.22);
                ctx.lineTo(w * 0.80, h * 0.48);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.30, h * 0.46);
                ctx.lineTo(w * 0.30, h * 0.80);
                ctx.lineTo(w * 0.70, h * 0.80);
                ctx.lineTo(w * 0.70, h * 0.46);
                ctx.stroke();
                break;

            case "repeat":
                /* 循环箭头 */
                ctx.beginPath();
                ctx.arc(w * 0.5, h * 0.5, w * 0.27, Math.PI * 0.72, Math.PI * 1.72);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(w * 0.66, h * 0.20);
                ctx.lineTo(w * 0.80, h * 0.30);
                ctx.lineTo(w * 0.66, h * 0.40);
                ctx.closePath();
                ctx.fill();
                break;

            case "plus":
                ctx.beginPath();
                ctx.moveTo(w * 0.5, h * 0.24);
                ctx.lineTo(w * 0.5, h * 0.76);
                ctx.moveTo(w * 0.24, h * 0.5);
                ctx.lineTo(w * 0.76, h * 0.5);
                ctx.stroke();
                break;

            default:
                break;
            }
        }
    }
}
