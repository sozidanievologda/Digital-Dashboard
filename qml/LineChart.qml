import QtQuick

Item {
    id: root

    property var points: []
    property string valueSuffix: ""
    property int hoverIndex: -1
    property real mouseX: 0
    property real mouseY: 0

    readonly property int plotLeft: 48
    readonly property int plotRight: 18
    readonly property int plotTop: 16
    readonly property int plotBottom: 28

    readonly property string hoverText: {
        if (root.hoverIndex < 0 || !root.points || root.hoverIndex >= root.points.length)
            return "";
        const point = root.points[root.hoverIndex];
        if (!point)
            return "";
        const value = point.count;
        if (value === undefined || value === null || isNaN(value))
            return "";
        return root.formatDayLong(point.date) + " · " + root.formatNumber(value)
            + (root.valueSuffix ? " " + root.valueSuffix : "");
    }

    function formatNumber(value) {
        const number = Math.round(Number(value));
        return number.toString().replace(/\B(?=(\d{3})+(?!\d))/g, " ");
    }

    function formatDay(iso) {
        if (!iso)
            return "";
        const parts = String(iso).split("-");
        if (parts.length < 3)
            return String(iso);
        return parts[2] + "." + parts[1];
    }

    function formatDayLong(iso) {
        if (!iso)
            return "";
        const parts = String(iso).split("-");
        if (parts.length < 3)
            return String(iso);
        return parts[2] + "." + parts[1] + "." + parts[0];
    }

    function valueAt(index) {
        if (!root.points || index < 0 || index >= root.points.length)
            return null;
        const value = root.points[index].count;
        if (value === undefined || value === null || isNaN(value))
            return null;
        return Number(value);
    }

    function maxCount() {
        let maximum = 0;
        if (!root.points)
            return 0;
        for (let i = 0; i < root.points.length; ++i) {
            const value = root.valueAt(i);
            if (value !== null)
                maximum = Math.max(maximum, value);
        }
        return maximum;
    }

    function niceStep(value) {
        if (value <= 1)
            return 1;
        const exponent = Math.floor(Math.log(value) / Math.LN10);
        const fraction = value / Math.pow(10, exponent);
        let niceFraction = 10;
        if (fraction < 1.5)
            niceFraction = 1;
        else if (fraction < 2.25)
            niceFraction = 2;
        else if (fraction < 3.75)
            niceFraction = 2.5;
        else if (fraction < 7.5)
            niceFraction = 5;
        return niceFraction * Math.pow(10, exponent);
    }

    function axisMax(rawMaximum) {
        if (rawMaximum <= 4)
            return { max: 4, ticks: 4 };
        const step = niceStep(rawMaximum / 4);
        const ticks = Math.max(1, Math.ceil(rawMaximum / step));
        return { max: ticks * step, ticks: ticks };
    }

    function colorWithAlpha(color, alpha) {
        return "rgba(" + Math.round(color.r * 255) + "," + Math.round(color.g * 255)
            + "," + Math.round(color.b * 255) + "," + alpha + ")";
    }

    function indexAtX(x) {
        const count = root.points ? root.points.length : 0;
        if (count === 0)
            return -1;
        const left = root.plotLeft;
        const plotWidth = root.width - root.plotLeft - root.plotRight;
        if (x < left || x > left + plotWidth)
            return -1;
        if (count === 1)
            return 0;
        const ratio = (x - left) / plotWidth;
        return Math.max(0, Math.min(count - 1, Math.round(ratio * (count - 1))));
    }

    onPointsChanged: {
        hoverIndex = -1;
        canvas.requestPaint();
    }
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true
        onPaint: {
            const ctx = getContext("2d");
            ctx.clearRect(0, 0, canvas.width, canvas.height);

            const w = canvas.width;
            const h = canvas.height;
            if (w < 40 || h < 40)
                return;

            const left = root.plotLeft;
            const right = root.plotRight;
            const top = root.plotTop;
            const bottom = root.plotBottom;
            const plotWidth = w - left - right;
            const plotHeight = h - top - bottom;
            if (plotWidth <= 0 || plotHeight <= 0)
                return;

            const count = root.points ? root.points.length : 0;
            const axis = root.axisMax(root.maxCount());
            const maximum = axis.max;
            const tickCount = axis.ticks;
            const xFor = function(index) {
                if (count <= 1)
                    return left + plotWidth / 2;
                return left + plotWidth * index / (count - 1);
            };
            const yFor = function(value) {
                return top + plotHeight - (Math.max(0, value) / maximum) * plotHeight;
            };

            ctx.font = "11px sans-serif";

            for (let i = 0; i <= tickCount; ++i) {
                const y = top + plotHeight * i / tickCount;
                const value = maximum * (tickCount - i) / tickCount;

                ctx.strokeStyle = Theme.grid;
                ctx.lineWidth = 1;
                ctx.beginPath();
                ctx.moveTo(left, y);
                ctx.lineTo(left + plotWidth, y);
                ctx.stroke();

                ctx.fillStyle = Theme.muted;
                ctx.textAlign = "right";
                ctx.textBaseline = "middle";
                ctx.fillText(root.formatNumber(value), left - 8, y);
            }

            const step = Math.max(1, Math.ceil(count / 6));
            for (let i = 0; i < count; i += step) {
                const x = xFor(i);
                ctx.fillStyle = Theme.muted;
                ctx.textAlign = "center";
                ctx.textBaseline = "top";
                ctx.fillText(root.formatDay(root.points[i].date), x, top + plotHeight + 8);
            }
            if (count > 0 && (count - 1) % step !== 0) {
                const x = xFor(count - 1);
                ctx.fillStyle = Theme.muted;
                ctx.textAlign = "center";
                ctx.textBaseline = "top";
                ctx.fillText(root.formatDay(root.points[count - 1].date), x, top + plotHeight + 8);
            }

            const visible = [];
            for (let i = 0; i < count; ++i) {
                const value = root.valueAt(i);
                if (value === null)
                    continue;
                visible.push({ x: xFor(i), y: yFor(value), value: value });
            }

            if (visible.length === 0) {
                ctx.fillStyle = Theme.muted;
                ctx.textAlign = "center";
                ctx.textBaseline = "middle";
                ctx.font = "12px sans-serif";
                ctx.fillText("Нет данных за выбранный период", left + plotWidth / 2, top + plotHeight / 2);
                return;
            }

            if (visible.length > 1) {
                ctx.beginPath();
                ctx.moveTo(visible[0].x, top + plotHeight);
                for (let i = 0; i < visible.length; ++i)
                    ctx.lineTo(visible[i].x, visible[i].y);
                ctx.lineTo(visible[visible.length - 1].x, top + plotHeight);
                ctx.closePath();

                const gradient = ctx.createLinearGradient(0, top, 0, top + plotHeight);
                gradient.addColorStop(0, root.colorWithAlpha(Theme.accent, 0.26));
                gradient.addColorStop(1, root.colorWithAlpha(Theme.accent, 0.0));
                ctx.fillStyle = gradient;
                ctx.fill();

                ctx.beginPath();
                ctx.moveTo(visible[0].x, visible[0].y);
                for (let i = 1; i < visible.length; ++i)
                    ctx.lineTo(visible[i].x, visible[i].y);
                ctx.strokeStyle = Theme.accent;
                ctx.lineWidth = 2;
                ctx.lineJoin = "round";
                ctx.lineCap = "round";
                ctx.stroke();
            }

            if (visible.length <= 40) {
                for (let i = 0; i < visible.length; ++i) {
                    const point = visible[i];
                    ctx.beginPath();
                    ctx.arc(point.x, point.y, visible.length === 1 ? 4 : 2.5, 0, Math.PI * 2);
                    ctx.fillStyle = Theme.card;
                    ctx.fill();
                    ctx.strokeStyle = Theme.accent;
                    ctx.lineWidth = 1.5;
                    ctx.stroke();
                }
            }

            if (root.hoverIndex >= 0 && root.hoverIndex < count) {
                const value = root.valueAt(root.hoverIndex);
                if (value !== null) {
                    const x = xFor(root.hoverIndex);
                    const y = yFor(value);

                    ctx.globalAlpha = 0.65;
                    ctx.strokeStyle = Theme.border;
                    ctx.lineWidth = 1;
                    ctx.beginPath();
                    ctx.moveTo(x, top);
                    ctx.lineTo(x, top + plotHeight);
                    ctx.stroke();
                    ctx.globalAlpha = 1.0;

                    ctx.beginPath();
                    ctx.arc(x, y, 4, 0, Math.PI * 2);
                    ctx.fillStyle = Theme.card;
                    ctx.fill();
                    ctx.strokeStyle = Theme.accent;
                    ctx.lineWidth = 2;
                    ctx.stroke();
                }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        onPositionChanged: function(mouse) {
            root.mouseX = mouse.x;
            root.mouseY = mouse.y;
            root.hoverIndex = root.indexAtX(mouse.x);
        }
        onExited: root.hoverIndex = -1
    }

    Rectangle {
        id: tooltip
        visible: root.hoverText.length > 0
        width: tooltipText.implicitWidth + 18
        height: tooltipText.implicitHeight + 12
        radius: 7
        color: Theme.card
        border.width: 1
        border.color: Theme.border
        x: Math.max(8, Math.min(root.width - width - 8, root.mouseX - width / 2))
        y: Math.max(8, root.mouseY - height - 14)

        Text {
            id: tooltipText
            anchors.centerIn: parent
            text: root.hoverText
            color: Theme.text
            font.pixelSize: 11
        }
    }

    Connections {
        target: Theme
        function onDarkChanged() {
            canvas.requestPaint();
        }
    }
}
