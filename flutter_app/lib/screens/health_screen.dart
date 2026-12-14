/// 健康資料頁面 - 以圖表呈現心率、血氧、步數的歷史趨勢
library;

import 'dart:async';

import 'package:flutter/material.dart';
import 'package:fl_chart/fl_chart.dart';
import 'package:intl/intl.dart';
import '../config/app_config.dart';
import '../models/user_data.dart';
import '../services/firebase_service.dart';
import '../widgets/health_card.dart';

class HealthScreen extends StatefulWidget {
  const HealthScreen({super.key});

  @override
  State<HealthScreen> createState() => _HealthScreenState();
}

class _HealthScreenState extends State<HealthScreen>
    with SingleTickerProviderStateMixin {
  final FirebaseService _firebaseService = FirebaseService();

  late TabController _tabController;
  StreamSubscription<HealthData?>? _latestSub;
  HealthData? _latestData;
  List<HealthData> _historyData = [];
  bool _isLoading = true;
  int _selectedDays = 7; // 預設顯示 7 天資料

  @override
  void initState() {
    super.initState();
    _tabController = TabController(length: 3, vsync: this);
    _loadData();
  }

  /// 載入健康資料
  Future<void> _loadData() async {
    // 監聽最新資料
    _latestSub = _firebaseService
        .streamLatestHealthData(AppConfig.ELDER_ID)
        .listen((data) {
      if (mounted) setState(() => _latestData = data);
    }, onError: (e) => debugPrint('健康資料監聽失敗: $e'));

    // 載入歷史資料
    await _loadHistory();
  }

  /// 載入指定天數的歷史資料
  Future<void> _loadHistory() async {
    if (!_isLoading) setState(() => _isLoading = true);
    try {
      final now = DateTime.now();
      final startDate = now.subtract(Duration(days: _selectedDays));
      final history = await _firebaseService.getHealthHistory(
        AppConfig.ELDER_ID,
        startDate: startDate,
        endDate: now,
      );
      if (mounted) {
        setState(() {
          _historyData = history;
          _isLoading = false;
        });
      }
    } catch (e) {
      if (mounted) {
        setState(() => _isLoading = false);
        ScaffoldMessenger.of(context).showSnackBar(
          SnackBar(content: Text('載入資料失敗：$e')),
        );
      }
    }
  }

  @override
  void dispose() {
    _latestSub?.cancel();
    _tabController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('健康資料'),
        bottom: TabBar(
          controller: _tabController,
          tabs: const [
            Tab(text: '心率', icon: Icon(Icons.favorite, size: 18)),
            Tab(text: '血氧', icon: Icon(Icons.air, size: 18)),
            Tab(text: '步數', icon: Icon(Icons.directions_walk, size: 18)),
          ],
        ),
      ),
      body: Column(
        children: [
          // 即時健康資料概覽
          _buildCurrentDataBar(),
          // 時間範圍選擇
          _buildTimeRangeSelector(),
          // 圖表區域
          Expanded(
            child: _isLoading
                ? const Center(child: CircularProgressIndicator())
                : TabBarView(
                    controller: _tabController,
                    children: [
                      _buildChartView(
                        dataExtractor: (d) => d.heartRate.toDouble(),
                        color: Colors.red,
                        label:
                            '心率 (bpm)　正常範圍 ${AppConfig.HEART_RATE_MIN}–${AppConfig.HEART_RATE_MAX}',
                        minY: 30,
                        maxY: 160,
                        normalMin: AppConfig.HEART_RATE_MIN.toDouble(),
                        normalMax: AppConfig.HEART_RATE_MAX.toDouble(),
                      ),
                      _buildChartView(
                        dataExtractor: (d) => d.spO2,
                        color: Colors.blue,
                        label:
                            '血氧 (%)　低於 ${AppConfig.SPO2_MIN.toStringAsFixed(0)}% 視為異常',
                        minY: 80,
                        maxY: 100,
                        normalMin: AppConfig.SPO2_MIN,
                      ),
                      _buildChartView(
                        dataExtractor: (d) => d.steps.toDouble(),
                        color: Colors.green,
                        label: '步數',
                        minY: 0,
                        maxY: null, // 自動計算
                      ),
                    ],
                  ),
          ),
        ],
      ),
    );
  }

  /// 頂部即時資料列
  Widget _buildCurrentDataBar() {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 12),
      child: Row(
        children: [
          Expanded(
            child: HealthCard(
              title: '心率',
              value: _latestData?.heartRate.toString() ?? '--',
              unit: 'bpm',
              icon: Icons.favorite,
              color: Colors.red,
              isAbnormal: _latestData?.isHeartRateAbnormal ?? false,
            ),
          ),
          Expanded(
            child: HealthCard(
              title: '血氧',
              value: _latestData?.spO2.toStringAsFixed(0) ?? '--',
              unit: '%',
              icon: Icons.air,
              color: Colors.blue,
              isAbnormal: _latestData?.isSpO2Abnormal ?? false,
            ),
          ),
        ],
      ),
    );
  }

  /// 時間範圍選擇器
  Widget _buildTimeRangeSelector() {
    return Padding(
      padding: const EdgeInsets.symmetric(horizontal: 16),
      child: Row(
        children: [
          const Text('時間範圍：', style: TextStyle(fontWeight: FontWeight.w500)),
          const SizedBox(width: 8),
          ...[1, 7, 30].map((days) {
            final label = days == 1 ? '24 小時' : '$days 天';
            return Padding(
              padding: const EdgeInsets.only(right: 8),
              child: ChoiceChip(
                label: Text(label),
                selected: _selectedDays == days,
                onSelected: (selected) {
                  if (selected) {
                    setState(() => _selectedDays = days);
                    _loadHistory();
                  }
                },
              ),
            );
          }),
        ],
      ),
    );
  }

  /// 建立圖表
  Widget _buildChartView({
    required double Function(HealthData) dataExtractor,
    required Color color,
    required String label,
    required double minY,
    double? maxY,
    double? normalMin,
    double? normalMax,
  }) {
    if (_historyData.isEmpty) {
      return const Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(Icons.show_chart, size: 64, color: Colors.grey),
            SizedBox(height: 16),
            Text('目前沒有資料', style: TextStyle(color: Colors.grey, fontSize: 16)),
          ],
        ),
      );
    }

    // 擷取資料點
    final spots = <FlSpot>[];
    for (var i = 0; i < _historyData.length; i++) {
      spots.add(FlSpot(i.toDouble(), dataExtractor(_historyData[i])));
    }

    // 自動計算 maxY，並確保 maxY > minY（避免格線間距為 0）
    var calculatedMaxY = maxY ??
        (spots.map((s) => s.y).reduce((a, b) => a > b ? a : b) * 1.2);
    if (calculatedMaxY <= minY) calculatedMaxY = minY + 10;

    final dateFormat =
        _selectedDays == 1 ? DateFormat('HH:mm') : DateFormat('MM/dd');

    // 正常範圍參考線
    final referenceLines = <HorizontalLine>[
      if (normalMin != null)
        HorizontalLine(
          y: normalMin,
          color: Colors.orange.withOpacity(0.7),
          strokeWidth: 1,
          dashArray: [5, 5],
        ),
      if (normalMax != null)
        HorizontalLine(
          y: normalMax,
          color: Colors.orange.withOpacity(0.7),
          strokeWidth: 1,
          dashArray: [5, 5],
        ),
    ];

    return Padding(
      padding: const EdgeInsets.all(16),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(label,
              style:
                  const TextStyle(fontSize: 16, fontWeight: FontWeight.bold)),
          const SizedBox(height: 16),
          Expanded(
            child: LineChart(
              LineChartData(
                minY: minY,
                maxY: calculatedMaxY,
                extraLinesData:
                    ExtraLinesData(horizontalLines: referenceLines),
                gridData: FlGridData(
                  show: true,
                  drawVerticalLine: false,
                  horizontalInterval: (calculatedMaxY - minY) / 5,
                  getDrawingHorizontalLine: (value) => FlLine(
                    color: Colors.grey.withOpacity(0.15),
                    strokeWidth: 1,
                  ),
                ),
                titlesData: FlTitlesData(
                  rightTitles: const AxisTitles(
                    sideTitles: SideTitles(showTitles: false),
                  ),
                  topTitles: const AxisTitles(
                    sideTitles: SideTitles(showTitles: false),
                  ),
                  bottomTitles: AxisTitles(
                    sideTitles: SideTitles(
                      showTitles: true,
                      reservedSize: 30,
                      interval: (_historyData.length / 5).ceilToDouble(),
                      getTitlesWidget: (value, meta) {
                        final index = value.toInt();
                        if (index >= 0 && index < _historyData.length) {
                          return Padding(
                            padding: const EdgeInsets.only(top: 8),
                            child: Text(
                              dateFormat.format(
                                _historyData[index].recordedAt,
                              ),
                              style: const TextStyle(fontSize: 10),
                            ),
                          );
                        }
                        return const SizedBox.shrink();
                      },
                    ),
                  ),
                ),
                borderData: FlBorderData(show: false),
                lineBarsData: [
                  LineChartBarData(
                    spots: spots,
                    isCurved: true,
                    color: color,
                    barWidth: 3,
                    isStrokeCapRound: true,
                    dotData: FlDotData(
                      show: spots.length < 20,
                      getDotPainter: (spot, percent, barData, index) {
                        return FlDotCirclePainter(
                          radius: 3,
                          color: Colors.white,
                          strokeWidth: 2,
                          strokeColor: color,
                        );
                      },
                    ),
                    belowBarData: BarAreaData(
                      show: true,
                      color: color.withOpacity(0.1),
                    ),
                  ),
                ],
                lineTouchData: LineTouchData(
                  touchTooltipData: LineTouchTooltipData(
                    getTooltipItems: (touchedSpots) {
                      return touchedSpots.map((spot) {
                        final index = spot.x.toInt();
                        final time = index < _historyData.length
                            ? DateFormat('MM/dd HH:mm')
                                .format(_historyData[index].recordedAt)
                            : '';
                        return LineTooltipItem(
                          '$time\n${spot.y.toStringAsFixed(0)}',
                          TextStyle(color: color, fontWeight: FontWeight.bold),
                        );
                      }).toList();
                    },
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }
}
