//#include "dnapplication.h"
#include "dncore.h"
#include "videoitem.h"
#include <QDebug>
#include <QQuickWindow>
#include <QQuickItem>
#include <QQmlEngine>



VideoItem::VideoItem(QObject *parent, DNCore* core, int index, QString title, int boatID, int videoNo, int qualityIndex, int PCPort)
    : QObject{parent},
      _core(core),
      _title(title),
      _boatID(boatID),
      _index(index),
    _videoIndex(videoNo),
    _currentPlayingVideoIndex(-1),
    _prePlayingVideoIndex(-1),
    _qualityIndex(qualityIndex),
    _PCPort(PCPort),
    _connectionPriority(0),
    _encoder(QString("h264")),
    _proxy(false),
    _requestFormat(true),
    _isPlaying(false),
    _isVideoInfo(false),
    _AIEnabled(false),
    _AIType(0),
    _worker(new GstVideoWorker(this)),
    _streamType(VideoItem::VIDEO_STREAM_TYPE_RTPUDP)
{
    (void) connect(this, &VideoItem::onStartComplete, this, [this](VideoItem::STATUS status) {
            qDebug() << "Video" << "Start complete, status:" << status;
            switch (status) {
            case VideoItem::STATUS_OK:
                break;
            case VideoItem::STATUS_INVALID_URL:
            case VideoItem::STATUS_INVALID_STATE:
                break;
            default:
                start();
                break;
            }
        });
    (void) connect(this, &VideoItem::onStopComplete, this, [this](VideoItem::STATUS status) {

                QTimer::singleShot(1000, this, [this]() {
                    qDebug() << "Restarting video receiver";
                    start();
                });

        });

    _worker->start();
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);
    connect(_core->networkManager(), &NetworkManager::cameraMsg, this, &VideoItem::onCameraMsg);
    (void) connect(&_watchdogTimer, &QTimer::timeout, this, &VideoItem::watchdogCheck);
    //_watchdogTimer.start(1000);


}

VideoItem::~VideoItem()
{

    cleanGstreamer();
    _worker->shutdown();

}

void VideoItem::_dispatchSignal(Task emitter)
{
    _signalDepth += 1;

    // QElapsedTimer timer;
    // timer.start();

    emitter();

    // qCDebug(GstVideoReceiverLog) << "Task took" << timer.elapsed() << "ms";

    _signalDepth -= 1;
}

void VideoItem::initVideo(QQuickItem *widget)
{
    //setenv("GST_DEBUG", "3,decodebin*:6,amc*:6,avdec*:6", 1);
    GstElement *sink = nullptr;
    _videoWidget = widget;
    qDebug() << "start the pipeline;";
    start();

}

void VideoItem::start()
{
    if (_needDispatch()) {
        _worker->dispatch([this]() { start(); });
        return;
    }

    if (_pipeline) {
        qDebug() << "pipeline Already running!";
        return;
    }

    QString gstcmd;

#ifdef ANDROID
    gstcmd = QString(
                 "udpsrc port=%1 ! "
                 "application/x-rtp, media=video, clock-rate=90000, payload=96 ! "
                 "rtpjitterbuffer mode=1 latency=200 ! "
                 "rtph264depay ! h264parse ! "
                 "amcviddec-c2exynosh264decoder ! "
                 "queue max-size-buffers=1 leaky=downstream ! "
                 "glupload ! "
                 "glcolorconvert ! "
                 "qml6glsink name=sink sync=false async=false "
                 ).arg(QString::number(_PCPort));
#else
    QString portRange = QString("%1-%2").arg((_PCPort-5201)*5+5201).arg((_PCPort-5201)*5+5201 + 5);
    int portNum = _PCPort -5200;
    switch (_streamType) {
    case VideoItem::VIDEO_STREAM_TYPE_RTPUDP:
        gstcmd = QString(
            "udpsrc port=%1 caps=\"application/x-rtp, media=video, clock-rate=90000, encoding-name=H264, payload=96\" ! "
            "tee name=t "
            // 分支 1：拆解 RTP -> 轉為 H.264 位元流 -> 解碼 -> 渲染至 QML 畫面
            "t. ! queue ! rtph264depay ! h264parse ! avdec_h264 ! glupload ! glcolorconvert ! qml6glsink name=sink "
            // 分支 2：維持原始 RTP 封包 -> 轉發給本機的其他服務 (例如 MediaMTX)
            "t. ! queue ! udpsink host=127.0.0.1 port=%2"
        ).arg(QString::number(_PCPort)).arg(QString::number(5000+portNum));
        //_watchdogTimer.stop();
        break;
    case VideoItem::VIDEO_STREAM_TYPE_RTSP:
        gstcmd = QString(
            "rtspsrc location=rtsp://127.0.0.1:8555/boat_stream "
            "latency=0 drop-on-latency=true protocols=udp "
            "port-range=%1 ! "  // <--- 強制指定 UDP Port 範圍
            "rtph264depay ! h264parse ! avdec_h264 ! "
            "watchdog timeout=3000 ! "
            "glupload ! glcolorconvert ! "
            "qml6glsink name=sink sync=false async=false"
        ).arg(portRange);
        break;
    default:
        gstcmd = QString("udpsrc port=%1 ! application/x-rtp, media=video, clock-rate=90000, payload=96 ! rtph264depay ! avdec_h264   !\
                  glupload ! glcolorconvert ! qml6glsink name=sink").arg(QString::number(_PCPort));
        break;
    }


#endif

    GError *error = nullptr;

    // 1. 嘗試解析建立 Pipeline
    _pipeline = gst_parse_launch(gstcmd.toLocal8Bit(), &error);

    // 2. 檢查解析是否失敗 (這步非常重要，阻擋後續崩潰)
    if (!_pipeline) {
        if (error) {
            qDebug() << "Pipeline 語法解析失敗:" << error->message;
            g_error_free(error);
        }
        qDebug() << "無法建立 Pipeline，請檢查 GStreamer 插件是否安裝完整。";
        QThread::sleep(1);
        return; // 直接退出，不要往下執行
    }

    // 有時候即便成功建立，也可能會有無害的 warning error，記得釋放
    if (error) {
        g_error_free(error);
    }

    // 3. 安全地取得 Sink 並設定
    _sink = gst_bin_get_by_name(GST_BIN(_pipeline), "sink");
    if (_sink) {
        GstPad *sinkPad = gst_element_get_static_pad(_sink, "sink");
        if (sinkPad) {
            gst_pad_add_probe(sinkPad, GST_PAD_PROBE_TYPE_BUFFER, padProbeCb, this, nullptr);
            gst_object_unref(sinkPad); // 記得釋放 pad
        }
        g_object_set(_sink, "widget", _videoWidget, NULL);
    } else {
        qDebug() << "警告：找不到名稱為 'sink' 的元件！";
    }

    // 4. 嘗試將 Pipeline 設定為播放狀態
    GstStateChangeReturn ret = gst_element_set_state(_pipeline, GST_STATE_PLAYING);

    // 5. 檢查啟動是否失敗
    if (ret == GST_STATE_CHANGE_FAILURE) {
        qDebug() << "Pipeline 狀態切換至 PLAYING 失敗！";

        // --- 啟動失敗的標準清理流程 ---
        gst_element_set_state(_pipeline, GST_STATE_NULL); // 設定回 NULL

        // 如果你有用類別成員 _sink，在這裡也必須清空它，否則會有殘留指標
        if (_sink) {
            gst_clear_object(&_sink);
        }
        gst_clear_object(&_pipeline); // 安全地釋放並將 _pipeline 設為 nullptr

        QThread::sleep(1);
        _dispatchSignal([this]() { emit onStartComplete(STATUS_FAIL); });
        return;
    }else{
        _dispatchSignal([this]() { emit onStartComplete(STATUS_OK); });
    }

    qDebug() << "Pipeline 啟動程序已觸發！";
}

void VideoItem::stopPipeline()
{
    if (_needDispatch()) {
        _worker->dispatch([this]() { stopPipeline(); });
        return;
    }

    if (_pipeline) {

        // 1. 安全分離 Video Sink，避免 Qt GUI 死鎖
        if (_sink) {
            // 檢查 sink 是否還掛在 pipeline 上
            GstObject *parent = gst_element_get_parent(_sink);
            if (parent) {
                // 強制將 sink 從 pipeline 中移除
                (void) gst_bin_remove(GST_BIN(_pipeline), _sink);
                gst_clear_object(&parent); // 釋放 get_parent 增加的計數
            }

            // 讓已經脫離管轄的 sink 獨立停止
            (void) gst_element_set_state(_sink, GST_STATE_NULL);

            // 安全釋放我們自己握有的 sink 指標
            gst_clear_object(&_sink);
        }

        // 2. 停止剩餘的 Pipeline (此時裡面已經沒有 Sink 了，不會卡死)
        (void) gst_element_set_state(_pipeline, GST_STATE_NULL);

        // 3. 清空 Pipeline 物件
        gst_clear_object(&_pipeline);
        _lastFrameTime = 0;
    }
    _dispatchSignal([this]() { emit onStopComplete(STATUS_OK); });
}

void VideoItem::cleanGstreamer()
{
    if (_pipeline) {
        // 1. 安全分離 Video Sink
        if (_sink) {
            GstObject *parent = gst_element_get_parent(_sink);
            if (parent) {
                (void) gst_bin_remove(GST_BIN(_pipeline), _sink);
                gst_clear_object(&parent);
            }
            (void) gst_element_set_state(_sink, GST_STATE_NULL);
            gst_clear_object(&_sink);
        }

        // 2. 停止剩餘的 Pipeline
        (void) gst_element_set_state(_pipeline, GST_STATE_NULL);

        // 3. 清空 Pipeline 物件
        gst_clear_object(&_pipeline);
        _lastFrameTime = 0;
    }
}
void VideoItem::handlePipelineError() {
    if (_needDispatch()) {
            _worker->dispatch([this]() { handlePipelineError(); });
            return;
        }

    qDebug() << "停止 Pipeline 並準備重連...";
    stopPipeline();



}

void VideoItem::watchdogCheck() {

    _worker->dispatch([this]() {
        if (! _isPlaying) return;
        if (!_pipeline) return;
        // 如果超過 3 秒沒有收到新畫面 (Timeout)
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        if (_lastFrameTime == 0) {
            _lastFrameTime = now;
        }
        if ((now - _lastFrameTime) > 3) {
            qDebug() << "看門狗觸發：超過 3 秒無畫面，判定斷線，準備重啟！";

            handlePipelineError(); // 呼叫你原本寫好的重啟邏輯
        }
    }
    );


}

GstPadProbeReturn VideoItem::padProbeCb(GstPad *pad, GstPadProbeInfo *info, gpointer user_data) {
    VideoItem *item = static_cast<VideoItem*>(user_data);
    item->_lastFrameTime = QDateTime::currentSecsSinceEpoch();
    return GST_PAD_PROBE_OK;
}

void VideoItem::setTitle(QString title)
{
    _title = title;
    emit titleChanged(title);
}

void VideoItem::setPCPort(int port)
{
    _PCPort = port;
    emit PCPortChanged(port);
}

void VideoItem::setBoatID(int ID)
{

    if(_core->boatManager()->getBoatbyID(ID) == 0){
        qDebug()<<"**Fatal:: VideoItem::setBoatID: ID out of range";
        return;
    }

    if(_boatID != ID){
        stop();
        //new list model
        _videoNoListModel.clear();
        _formatListModel.clear();
        _formatStringListModel.clear();
        emit videoNoListModelChanged(_videoNoListModel);
        emit qualityListModelChanged(_formatListModel);
        emit formatListStringModelChanged(_formatStringListModel);

        _boatID = ID;
        _requestFormat = true;
        _prePlayingVideoIndex = -1;
        _currentPlayingVideoIndex = -1;
        //emit requestFormat(this);

    }
}

void VideoItem::setIndex(int index)
{
    _index = index;
    emit indexChanged(index);
}

void VideoItem::setVideoIndex(int index)
{
    if(index >= _videoNoListModel.size() || index < 0){
        qDebug()<<"**Fatal:: VideoItem::setVideoNo: index out of range";
        return;
    }
    _videoIndex = index;
    _formatListModel.clear();
    _formatStringListModel.clear();

    QList<int> h = _videoFormatList[_videoNoListModel.at(index).toInt()];
    for(int i = 0; i< h.size(); i++){
        _formatListModel<<QString::number(h[i]);
        _formatStringListModel<<_core->configManager()->videoFormatString(h[i]);
    }
    if(_formatListModel.size() > 0){
        _qualityIndex = 0;
    }
    emit videoNoListModelChanged(_videoNoListModel);
    emit qualityListModelChanged(_formatListModel);
    emit formatListStringModelChanged(_formatStringListModel);
    emit videoIndexChanged(index);
    qDebug()<<"========videoIndex:"<<videoIndex();


}

void VideoItem::getVideoFormatByIndex(int index)
{
    if(index >= _videoNoListModel.size()){
        qDebug()<<"**Fatal:: VideoItem::setVideoNo: index out of range";
        return;
    }
    _formatListModel.clear();
    _formatStringListModel.clear();

    QList<int> h = _videoFormatList[_videoNoListModel.at(index).toInt()];
    for(int i = 0; i< h.size(); i++){
        _formatListModel<<QString::number(h[i]);
        _formatStringListModel<<_core->configManager()->videoFormatString(h[i]);

    }
    if(_formatListModel.size() > 0){
        _qualityIndex = 0;
    }
    emit qualityListModelChanged(_formatListModel);
    emit formatListStringModelChanged(_formatStringListModel);
}

void VideoItem::setVideoFormat(QByteArray data)
{
    //if(!_requestFormat) return;

    _requestFormat = false;
    QString currentvideoNo = QString();
    qDebug()<<"VideoItem:"<<_index<<" [setvideoformat]";
    qDebug()<<"operation:"<<int(data[0]);
    qDebug()<<"viewport:"<<int(data[1]);
    qDebug()<<"videoIndex:"<<int(data[2]);



    _videoNoListModel.clear();
    _formatListModel.clear();
    _formatStringListModel.clear();
    _videoFormatList.clear();
    int videoNo;
    int qualityIndex;
    int videoIndex_occupied = int(data[2]);

    data.remove(0,3);
    if(data.size()%2 != 0 || data.size()/2 == 0){
        qDebug()<<"**Fatal::VideoItem::setVideoNo: wrong format message:"<<data.size();
        return;
    }
    for(int i = 0; i < data.size(); i+=2){
        videoNo = int(data[i]);
        qualityIndex = int(data[i+1]);
        _videoFormatList[videoNo].append(qualityIndex);
    }

    QMap<int, QList<int>>::const_iterator h = _videoFormatList.constBegin();
    while(h != _videoFormatList.constEnd()){
        _videoNoListModel<<QString::number(h.key());
        ++h;
    }
    setVideoIndex(videoIndex_occupied);

    //emit videoNoListModelChanged(_videoNoListModel);
}

void VideoItem::setVideoStatus(QByteArray data)
{
        emit qualityIndexChanged(int(data[3]));
        emit aiTypeChanged(int(data[4]));
        emit statusChanged(int(data[5]));
        emit recordingChanged(int(data[6]));
        qDebug()<<"VideoItem:"<<_index<<" [getVideoStatus] status:"<<_status;

}

void VideoItem::setCurrentVideoStatus(QByteArray data)
{
    if(_videoIndex == int(data[1])){
        emit qualityIndexChanged(int(data[2]));
        emit aiTypeChanged(int(data[3]));
        _status = int(data[4]);
        if(_status == 0){
            _isPlaying = false;
        }else{
            _isPlaying = true;
        }
        _recording = int(data[5]);
        emit statusChanged(int(data[4]));
        emit recordingChanged(int(data[5]));
        qDebug()<<"VideoItem:"<<_index<<" [update current VideoStatus] status:"<<_status;
    }
}

void VideoItem::setQualityIndex(int no)
{
    if(no >= _formatListModel.size() || no < 0){
        qDebug()<<"**Fatal:: VideoItem::setQualityIndex: index out of range";
        return;
    }
    _qualityIndex = no;
    emit qualityIndexChanged(_qualityIndex);
}

void VideoItem::setDisplay(WId xwinid)
{
    _xwinid = xwinid;
}

void VideoItem::setConnectionPriority(int connectionType)
{
    qDebug()<<"VideoItem:: connectionTypeChanged: index:"<<_index<<", pre:"<<_connectionPriority<<", now:"<<connectionType;
    qDebug()<<"isPlaying:"<<(_isPlaying?"yes":"no");
    if(_connectionPriority != connectionType){
        _connectionPriority = connectionType;
        if(_isPlaying){
            qDebug()<<"VideoItem:: connectionTypeChanged:STOP & PLAY";
            stop();
            play(_currentPlayingVideoIndex, _qualityIndex, _AIType);
        }else{
        }
    }

}

void VideoItem::play(int videoIndex, int qualityIndex, uint8_t aitype)
{
    //QSound::play(":/imports/DenovoUI/images/79.wav");
    qDebug()<<"VideoItem::play, videoIndex:"<<videoIndex<<", qualityIndex:"<<qualityIndex;
    if(_boatID == -1 || videoIndex == -1 || qualityIndex == -1) return;
    if(videoIndex >= _videoNoListModel.size()){
        qDebug()<<"**Fatal:: VideoItem::setVideoNo: index out of range";
        return;
    }
    if(qualityIndex >= _formatListModel.size()){
        qDebug()<<"**Fatal:: VideoItem::setQualityIndex: index out of range";
        return;
    }
    _videoIndex = videoIndex;
    _qualityIndex = qualityIndex;
    _AIType = aitype;
    int tempIndex = _videoIndex;
    if(_isPlaying && _prePlayingVideoIndex!=-1){
        _prePlayingVideoIndex = _currentPlayingVideoIndex;
        stop();
    }
    _videoIndex =tempIndex;
    _currentPlayingVideoIndex = _videoIndex;
    _isPlaying = true;
    emit videoPlayed(this);
}

void VideoItem::stop()
{
    if(_isPlaying){
        _isPlaying = false;

    }
    qDebug()<<"stop:"<<_videoIndex;
    emit videoStoped(this);
    stopPipeline();
}

void VideoItem::setAIEnabled(bool enabled)
{

    _AIEnabled = enabled;
}

void VideoItem::setAIType(uint8_t type)
{
    _AIType = type;
}

void VideoItem::update()
{
    //new list model
    emit requestFormat(this);

}

void VideoItem::setAsSeagrassCamera(int videoIndex, int qualityIndex)
{

    qDebug()<<"VideoItem::play, videoIndex:"<<videoIndex<<", qualityIndex:"<<qualityIndex;
    if(_boatID == -1 || videoIndex == -1 || qualityIndex == -1) return;
    if(videoIndex >= _videoNoListModel.size()){
        qDebug()<<"**Fatal:: VideoItem::setVideoNo: index out of range";
        return;
    }
    if(qualityIndex >= _formatListModel.size()){
        qDebug()<<"**Fatal:: VideoItem::setQualityIndex: index out of range";
        return;
    }
    _videoIndex = videoIndex;
    _qualityIndex = qualityIndex;
    int tempIndex = _videoIndex;
    if(_isPlaying && _prePlayingVideoIndex!=-1){
        _prePlayingVideoIndex = _currentPlayingVideoIndex;
        stop();
    }
    _videoIndex =tempIndex;
    _currentPlayingVideoIndex = _videoIndex;
    _isPlaying = true;
    emit setAsSeagrassCameraSignal(this);
}

void VideoItem::startSeagrassCameraRecording()
{
    emit startSeagrassCameraRecordingSignal(this);
}

void VideoItem::stopSeagrassCameraRecording()
{
    emit stopSeagrassCameraRecordingSignal(this);
}

void VideoItem::setProxy(bool isProxy)
{
    _proxy = isProxy;

}

void VideoItem::setEncoder(QString encoder)
{

    if(_encoder != encoder){
        _encoder = encoder;
        QString gstcmd;

        if(_encoder == "h264"){
            // 使用 decodebin 自動選取硬體解碼器 (MediaCodec)
            gstcmd = QString("udpsrc port=%1 ! application/x-rtp, media=video, clock-rate=90000, payload=96 ! "
                             "rtph264depay ! decodebin ! videoconvert ! "
                             "qml6glsink name=mySink2").arg(_PCPort);
        } else {
            gstcmd = QString("udpsrc port=%1 ! application/x-rtp, media=video, clock-rate=90000, payload=96 ! "
                             "rtpjpegdepay ! decodebin ! videoconvert ! "
                             "qml6glsink name=mySink2").arg(_PCPort);
        }
        gst_element_set_state (_pipeline, GST_STATE_NULL);

        _pipeline= gst_parse_launch(gstcmd.toLocal8Bit(), NULL);
        _sink = gst_bin_get_by_name((GstBin*)_pipeline,"mySink2");
        gst_video_overlay_set_window_handle (GST_VIDEO_OVERLAY (_sink), _xwinid);
        gst_element_set_state (_pipeline,
            GST_STATE_PLAYING);

        if(_videoWidget != nullptr){
            g_object_set(_sink, "widget", _videoWidget, NULL);
        }
    }
}

QString VideoItem::videoFormat()
{
    if(_qualityIndex == -1){
        qDebug()<<"**Warning: VideoItem::videoFormat: _qualityIndex = -1";
        return QString("");
    }
    return _formatListModel[_qualityIndex];

}

void VideoItem::processDetection(QByteArray data)
{
    _detectionMatrixModel.clear();

    for(int i = 0; i< data.size(); ){
        if(i%17==0){
            uint8_t x;
            memcpy(&x, data.data()+i, sizeof(uint8_t));
            _detectionMatrixModel.append(x);
            i += 1;
        }else if(i%17==9){
            float x;
            float y;
            memcpy(&x, data.data()+i, sizeof(float));
            _detectionMatrixModel.append(x*100);
            memcpy(&y, data.data()+i+4, sizeof(float));
            _detectionMatrixModel.append(y*100);
            i+=8;

        }else{
            uint16_t x;
            memcpy(&x, data.data()+i, sizeof(uint16_t));
            _detectionMatrixModel.append(x);
            i += 2;
        }


    }
    emit detectionMatrixModelChanged(_detectionMatrixModel);
}

void VideoItem::onCameraMsg(uint8_t boatID, QByteArray msg)
{
    qDebug()<<"VideoItem::onCameraMsg videoItem index:"<<_index<<" , boatID:"<<boatID<<" , _boatID:"<<_boatID;
    if(boatID == _boatID){


    }
}


void VideoItem::getVideoStatus(uint8_t videoIndex)
{
    char rawdata[3];

    uint8_t operation = 7;


    memcpy(rawdata, &operation, sizeof(uint8_t));
    memcpy(rawdata+1, &_index, sizeof(uint8_t));
    memcpy(rawdata+2, &videoIndex, sizeof(uint8_t));

    QByteArray msg = QByteArray(rawdata,3);
    qDebug()<<"DNVideoManager::on get videoformat";
    //if(msg == QString("")) return;
    emit sendMsg(_boatID, _core->configManager()->message("COMMAND"), msg);
}

void VideoItem::setAIModelReady(uint8_t model_index, uint8_t isReady)
{
        emit modelReady(model_index, isReady);
}

bool VideoItem::_needDispatch()
{
    return _worker->needDispatch();
}


GstVideoWorker::GstVideoWorker(QObject *parent)
    : QThread(parent)
{
    // qCDebug(GstVideoReceiverLog) << this;
}

GstVideoWorker::~GstVideoWorker()
{
    // qCDebug(GstVideoReceiverLog) << this;
}

bool GstVideoWorker::needDispatch() const
{
    return (QThread::currentThread() != this);
}

void GstVideoWorker::dispatch(Task task)
{
    QMutexLocker lock(&_taskQueueSync);
    _taskQueue.enqueue(task);
    _taskQueueUpdate.wakeOne();
}

void GstVideoWorker::shutdown()
{
    if (needDispatch()) {
        dispatch([this]() { _shutdown = true; });
        (void) QThread::wait(2000);
    } else {
        QThread::quit();
    }
}

void GstVideoWorker::run()
{
    while (!_shutdown) {
        _taskQueueSync.lock();

        while (_taskQueue.isEmpty()) {
            _taskQueueUpdate.wait(&_taskQueueSync);
        }

        const Task task = _taskQueue.dequeue();

        _taskQueueSync.unlock();

        task();
    }
}
