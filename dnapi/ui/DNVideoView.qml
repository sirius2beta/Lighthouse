import QtQuick 2.15
import QtQuick.Window 2.15
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.15
import QtQuick.Effects

import DeNovoViewer 1.0
import DeNovoViewer.Boat 1.0


import QtQml.Models
import org.freedesktop.gstreamer.Qt6GLVideoItem

Item {
    id: _root
    property Item pipView
    property Item pipState: videoPipState
    property bool isFull: videoPipState.state === videoPipState.fullState
    property string videoObjectName //required, bind to C++ gstreamer g_object_set
    property int display_no: 0
    property int h_resolution: 1080
    property int w_resolution: 1920
    property real ratio: w_resolution/h_resolution
    property real seagrassImgUpdateInterval: 1000

    PipState {
        id:         videoPipState
        pipView:    _root.pipView
        isDark:     true
    }

    Material.theme: Material.Dark
    Material.accent: Material.Purple
    property bool controlHide: true
    property int _index: 0
    property VideoItem videoItem

    property var labelMap : [
        "person",         "bicycle",    "car",           "motorbike",     "aeroplane",   "bus",           "train",
        "truck",          "boat",       "traffic light", "fire hydrant",  "stop sign",   "parking meter", "bench",
        "bird",           "cat",        "dog",           "horse",         "sheep",       "cow",           "elephant",
        "bear",           "zebra",      "giraffe",       "backpack",      "umbrella",    "handbag",       "tie",
        "suitcase",       "frisbee",    "skis",          "snowboard",     "sports ball", "kite",          "baseball bat",
        "baseball glove", "skateboard", "surfboard",     "tennis racket", "bottle",      "wine glass",    "cup",
        "fork",           "knife",      "spoon",         "bowl",          "banana",      "apple",         "sandwich",
        "orange",         "broccoli",   "carrot",        "hot dog",       "pizza",       "donut",         "cake",
        "chair",          "sofa",       "pottedplant",   "bed",           "diningtable", "toilet",        "tvmonitor",
        "laptop",         "mouse",      "remote",        "keyboard",      "cell phone",  "microwave",     "oven",
        "toaster",        "sink",       "refrigerator",  "book",          "clock",       "vase",          "scissors",
        "teddy bear",     "hair drier", "toothbrush"
    ]


    Rectangle{
        id: background
        anchors.fill: parent
        color: isFull?"#000000":"#222222"
        radius: isFull?0:10
        clip: true
        border.width: isFull?0:1

        GstGLQt6VideoItem {
            id: video
            objectName: videoObjectName
            anchors.fill: parent
            anchors.margins: 1
        }
        Item{
            id: _flightIndicator
            anchors.fill: parent
            visible: isFull && videoItem.AIType !== 2
            Image {
                anchors.verticalCenter: parent.verticalCenter
                anchors.horizontalCenter: parent.horizontalCenter
                height: 80
                fillMode: Image.PreserveAspectFit
                id: _thumbnail2
                source: "qrc:/res/videoMiddleIndicater.png"
            }
        }
    }

    VideoView{
        id: flight_indicator
        visible: isFull && videoItem.AIType !== 2
        anchors.fill: parent
        rollAngle:-parseFloat(DeNovoViewer.sensorManager.mav1Model.get(6).displayValue)*57.29
        pitch:parseFloat(DeNovoViewer.sensorManager.mav1Model.get(5).displayValue)*57.29
    }


    ListModel {
        id: detect_model
    }

    // AI偵測框
    // ==========
    Repeater {
        id: detection_box
        model: detect_model
        delegate: Rectangle {
            visible: isFull && (videoItem.AIType == 1)
            x: model.x
            y: model.y
            width: model.width
            height: model.height
            color: "transparent"
            property int lw: 2
            property string box_color: "#55ff88"
            Rectangle{
                x: 0
                y:-35
                width:30
                height:30
                color: box_color
                radius: 4
                border.width: 2
                border.color: "#ffffff"
                Image {
                    anchors.margins: 2
                    anchors.fill: parent
                    source: "qrc:/res/warning.png"
                }
            }

            Text{
                x: 40
                y: -30
                text: String(model.cy/100)+" m"
                color: box_color
            }


            Rectangle{
                color: box_color
                width: parent.width/3
                height:lw
            }
            Rectangle{
                color: box_color
                width: lw
                height:parent.height/3
            }
            Rectangle{
                color: box_color
                x:parent.width-width
                width: parent.width/3
                height: lw
            }
            Rectangle{
                color: box_color
                x:parent.width-width
                width: lw
                height:parent.height/3
            }
            Rectangle{
                color: box_color
                y:parent.height-height
                width: parent.width/3
                height: lw
            }
            Rectangle{
                color: box_color
                y:parent.height-height
                width: lw
                height:parent.height/3
            }
            Rectangle{
                color: box_color
                x:parent.width-width
                y:parent.height-height
                width: parent.width/3
                height:lw
            }
            Rectangle{
                color: box_color
                x:parent.width-width
                y:parent.height-height
                width: lw
                height: parent.height/3
            }
        }
    }
    // 測距雷達
    // ==========
    Rectangle{
        id: radar
        visible: isFull
        width:parent.height/5
        height: parent.height/5
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.margins: 10
        color: "#333333"
        border.color: "#555555"
        radius:width/2
        opacity: 0.5
        clip: true
        Image {
            anchors.fill: parent
            source: "qrc:/res/radar.png"
        }



        Repeater {
            model: detect_model
            delegate: Rectangle {
                width:4
                height:4
                x: -model.cx*5/parent.radius-width/2+parent.radius
                y: (model.cy>0 ||model.cy<5)? -model.cy*5/parent.radius+parent.radius: 0
                color:"#ff5555"
            }
        }
    }













    // 海草偵測視窗
    // 新的海草偵測回傳使用API取得海草照片與遮罩
    Rectangle {
        id: seagrassContainer
        visible: videoItem && videoItem.AIType === 2
        anchors.fill: parent
        color: "transparent"

        property int retryCount: 0
        property int maxRetries: 3
        property int minViewDuration: 1000 // 載入完成後至少停留 1 秒
        property bool isActive: videoItem && videoItem.AIType === 2

        // 0 代表目前顯示 slotA、下一張載入 slotB；1 代表目前顯示 slotB、下一張載入 slotA
        property int activeSlot: 0
        property int loadingSlot: 1
        property bool hasShownAnyFrame: false
        property real latestCoverage: 0

        function getImageApiBaseUrl() {
            var boatIP = "100.127.136.93"
            if (DeNovoViewer.boatManager && DeNovoViewer.boatManager.activeBoat) {
                if (DeNovoViewer.boatManager.activeBoat.primaryConnected) {
                    boatIP = DeNovoViewer.boatManager.activeBoat.PIP
                } else {
                    boatIP = DeNovoViewer.boatManager.activeBoat.SIP
                }
            }
            return "http://" + boatIP + ":5000/api/image/"
        }

        function fetchLatestCoverage() {
            var apiBaseUrl = getImageApiBaseUrl()
            var timestamp = new Date().getTime()
            var url = apiBaseUrl + "latestcoverage?t=" + timestamp

            var xhr = new XMLHttpRequest()
            xhr.onreadystatechange = function() {
                if (xhr.readyState !== XMLHttpRequest.DONE) return

                if (xhr.status >= 200 && xhr.status < 300) {
                    var rawText = xhr.responseText ? xhr.responseText.trim() : ""
                    var parsedValue = NaN

                    try {
                        var json = JSON.parse(rawText)
                        if (typeof json === "number") {
                            parsedValue = json
                        } else if (json && typeof json.coverage !== "undefined") {
                            parsedValue = Number(json.coverage)
                        }
                    } catch (e) {
                        parsedValue = parseFloat(rawText)
                    }

                    if (!isNaN(parsedValue) && isFinite(parsedValue)) {
                        latestCoverage = parsedValue
                        console.log("Updated coverage:", latestCoverage)
                    } else {
                        console.log("Invalid coverage response:", rawText)
                    }
                } else {
                    console.log("Failed to fetch coverage, HTTP status:", xhr.status)
                }
            }

            xhr.open("GET", url)
            xhr.send()
        }

        function getLoadingSlotItem() {
            return loadingSlot === 0 ? slotA : slotB
        }

        function stopAllTimers() {
            seagrassUpdateTimer.stop()
            retryTimer.stop()
            minViewTimer.stop()
            retryCount = 0
        }

        function promoteSlotToTop(targetSlot) {
            activeSlot = targetSlot
            hasShownAnyFrame = true

            if (targetSlot === 0) {
                slotA.z = 2
                slotB.z = 1
                slotA.visible = true
            } else {
                slotB.z = 2
                slotA.z = 1
                slotB.visible = true
            }

            // 畫面切換至新就緒圖層時同步更新覆蓋率
            fetchLatestCoverage()

            seagrassUpdateTimer.stop()
            retryTimer.stop()
            retryCount = 0
            minViewTimer.restart()
        }

        function startLoadNextFrame() {
            if (!isActive) {
                stopAllTimers()
                return
            }

            seagrassUpdateTimer.stop()
            retryTimer.stop()
            minViewTimer.stop()
            retryCount = 0

            var nextSlot = hasShownAnyFrame ? (activeSlot === 0 ? 1 : 0) : 0
            loadingSlot = nextSlot

            var target = getLoadingSlotItem()
            target.frameReadyEmitted = false
            target.z = hasShownAnyFrame ? 1 : 2
            target.visible = !hasShownAnyFrame

            var apiBaseUrl = getImageApiBaseUrl()
            var timestamp = new Date().getTime()

            target.loadUrls(
                apiBaseUrl + "latest?t=" + timestamp,
                apiBaseUrl + "latestmask?t=" + timestamp
            )

            console.log("Loading into slot " + nextSlot + ": " + target.baseSource)

            if (target.isBothReady()) {
                target.frameReadyEmitted = true
                promoteSlotToTop(nextSlot)
            } else {
                seagrassUpdateTimer.restart()
            }
        }

        onIsActiveChanged: {
            if (isActive) {
                startLoadNextFrame()
            } else {
                stopAllTimers()
            }
        }

        Component.onCompleted: {
            if (isActive) {
                startLoadNextFrame()
            }
        }

        component SeagrassLayerSlot : Item {
            id: slotRoot
            property int slotIndex: 0
            property bool frameReadyEmitted: false
            property alias baseSource: photoBase.source
            property alias maskSourceUrl: photoMask.source

            anchors.fill: parent

            function isBothReady() {
                return photoBase.status === Image.Ready && photoMask.status === Image.Ready
            }

            function isLoading() {
                return photoBase.status === Image.Loading || photoMask.status === Image.Loading
            }

            function hasError() {
                return photoBase.status === Image.Error || photoMask.status === Image.Error
            }

            function loadUrls(baseUrl, maskUrl) {
                photoBase.source = baseUrl
                photoMask.source = maskUrl
            }

            function checkReady() {
                if (!seagrassContainer.isActive || frameReadyEmitted) return
                if (seagrassContainer.loadingSlot !== slotIndex) return

                if (isBothReady()) {
                    frameReadyEmitted = true
                    seagrassContainer.promoteSlotToTop(slotIndex)
                }
            }

            Image {
                id: photoBase
                anchors.fill: parent
                anchors.margins: 1
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: false
                source: ""
                onStatusChanged: slotRoot.checkReady()
            }

            Item {
                width: photoBase.paintedWidth
                height: photoBase.paintedHeight
                anchors.centerIn: photoBase
                visible: true

                Image {
                    id: photoMask
                    source: ""
                    anchors.fill: parent
                    fillMode: Image.Stretch
                    asynchronous: true
                    cache: false
                    visible: false
                    onStatusChanged: slotRoot.checkReady()
                }

                MultiEffect {
                    anchors.fill: parent
                    source: photoMask
                    visible: slotRoot.isBothReady()
                    colorization: 1.0
                    colorizationColor: "#FF0000"
                    opacity: 0.5
                    maskEnabled: true
                    maskSource: photoMask
                }
            }
        }

        SeagrassLayerSlot {
            id: slotA
            slotIndex: 0
            z: 2
            visible: false
        }

        SeagrassLayerSlot {
            id: slotB
            slotIndex: 1
            z: 1
            visible: false
        }

        // 覆蓋率數值顯示徽章
        Rectangle {
            id: coverageBadge
            z: 5
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.rightMargin: _root.isFull ? 80: 0
            visible: seagrassContainer.hasShownAnyFrame
            width: coverageLabel.implicitWidth + 16
            height: coverageLabel.implicitHeight + 8
            radius: 4
            color: "#AA000000"

            Text {
                id: coverageLabel
                anchors.centerIn: parent
                text: seagrassContainer.latestCoverage.toFixed(1) + "%"
                color: "#FFFFFF"
                font.pointSize: _root.isFull? 32 : 24
                font.bold: true
            }
        }

        // 首張尚未顯示前的狀態提示
        Text {
            anchors.centerIn: parent
            z: 10
            visible: !seagrassContainer.hasShownAnyFrame
            text: {
                var currentLoader = seagrassContainer.getLoadingSlotItem()
                if (currentLoader.isLoading()) return "圖片載入中..."
                if (currentLoader.hasError()) return "圖片載入失敗"
                return ""
            }
            color: "#888888"
            font.pointSize: 9
        }

        Timer {
            id: minViewTimer
            interval: seagrassContainer.minViewDuration
            repeat: false
            running: false

            onTriggered: {
                if (!seagrassContainer.isActive) {
                    seagrassContainer.stopAllTimers()
                    return
                }
                seagrassContainer.startLoadNextFrame()
            }
        }

        Timer {
            id: seagrassUpdateTimer
            interval: seagrassImgUpdateInterval
            repeat: false
            running: false

            onTriggered: {
                if (!seagrassContainer.isActive) {
                    seagrassContainer.stopAllTimers()
                    return
                }

                var loader = seagrassContainer.getLoadingSlotItem()
                if (loader.isBothReady()) {
                    seagrassContainer.promoteSlotToTop(seagrassContainer.loadingSlot)
                } else if (!loader.isLoading()) {
                    seagrassContainer.startLoadNextFrame()
                } else {
                    seagrassContainer.retryCount = 1
                    console.log("Slot " + seagrassContainer.loadingSlot + " still loading, waiting 2s (attempt " + seagrassContainer.retryCount + "/" + seagrassContainer.maxRetries + ")")
                    retryTimer.start()
                }
            }
        }

        Timer {
            id: retryTimer
            interval: 2000
            repeat: false
            running: false

            onTriggered: {
                if (!seagrassContainer.isActive) {
                    seagrassContainer.stopAllTimers()
                    return
                }

                var loader = seagrassContainer.getLoadingSlotItem()
                if (loader.isBothReady()) {
                    seagrassContainer.promoteSlotToTop(seagrassContainer.loadingSlot)
                    return
                }

                if (!loader.isLoading()) {
                    seagrassContainer.startLoadNextFrame()
                    return
                }

                if (seagrassContainer.retryCount < seagrassContainer.maxRetries) {
                    seagrassContainer.retryCount += 1
                    console.log("Slot " + seagrassContainer.loadingSlot + " still loading, waiting 2s (attempt " + seagrassContainer.retryCount + "/" + seagrassContainer.maxRetries + ")")
                    retryTimer.start()
                } else {
                    console.log("Slot " + seagrassContainer.loadingSlot + " load timeout after " + seagrassContainer.maxRetries + " retries, loading next.")
                    seagrassContainer.startLoadNextFrame()
                }
            }
        }
    }











    // 目前視窗編號
    // ==========
    Rectangle{
        id: video_display_no
        width: 200
        height: 200
        color: "#55555555"
        radius: 10
        anchors.centerIn: parent
        visible: isFull
        Text{
            anchors.centerIn: parent
            text: display_no
            color: "#bbbbbb"
            font.pixelSize: 80
        }
    }
    // 自適應影片長寬
    Connections {
        target: videoItem
        function onVideoPlayed(){
            console.log("play")
            if(videoItem.qualityIndex === 0){
                _root.w_resolution = 1920
                _root.h_resolution = 1080
            }else if(videoItem.qualityIndex === 1){
                _root.w_resolution = 1280
                _root.h_resolution = 720
            }else if(videoItem.qualityIndex === 2){
                _root.w_resolution = 640
                _root.h_resolution = 480
            }else if(videoItem.qualityIndex === 2){
                _root.w_resolution = 320
                _root.h_resolution = 240
            }



        }
    }
    // 偵測框顯示邏輯
    Connections {
        target: videoItem
        function onDetectionMatrixModelChanged(model){
            // 安全檢查：確保解析度大於 0
            if (_root.h_resolution <= 0 || _root.w_resolution <= 0) return;

            var count = model.length / 7
            var videoRatio = 1
            var dx = 0
            var dy = 0

            // 使用明確的 _root.ratio 以避免變數找不到的問題
            if (background.width / background.height > _root.ratio) {
                // 寬度有餘，影像高度填滿，左右留黑邊
                videoRatio = background.height / _root.h_resolution
                dx = (background.width - (background.height * _root.ratio)) / 2
                dy = 0
            } else {
                // 高度有餘，影像寬度填滿，上下留黑邊
                videoRatio = background.width / _root.w_resolution
                dy = (background.height - (background.width / _root.ratio)) / 2
                dx = 0
            }
            detect_model.clear()
            for(var i = 0; i < count; i++){
                // 計算縮放後的座標
                var box_x = model[i*7 + 1] * videoRatio + dx
                var box_y = model[i*7 + 2] * videoRatio + dy
                var box_w = model[i*7 + 3] * videoRatio
                var box_h = model[i*7 + 4] * videoRatio

                // 確保數值不是 NaN
                if (!isNaN(box_x)) {
                    detect_model.append({
                        "x": box_x,
                        "y": box_y,
                        "width": box_w,
                        "height": box_h,
                        "cx": model[i*7 + 5],
                        "cy": model[i*7 + 6]
                    })
                }
            }
        }
    }
    Rectangle{
        id: border
        anchors.fill: parent
        color: "#00000000"
        //radius: isFull?0:10
        border.width: isFull?0:1
        border.color: "#555555"
    }

    onIsFullChanged: fade_in_out_animation.start()
    SequentialAnimation{
        id: fade_in_out_animation
        PropertyAnimation{ target: video_display_no; property: "opacity"; to: 1 ; duration:100}
        PropertyAnimation{ target: video_display_no; property: "opacity"; to: 1 ; duration:500}
        PropertyAnimation{ target: video_display_no; property: "opacity"; to: 0 ; duration:500}

    }

    function setIndex(index){
        _index = index
        videoItem = DeNovoViewer.videoManager.getVideoItem(index)
        videoItem.setBlockID(_index)
    }

    Component.onCompleted: {
        setIndex(_index)
    }

}
