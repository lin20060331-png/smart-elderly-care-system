/// 健康数据页面 - 图表展示心率、血氧、步数、睡眠历史趋势
library;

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
  static const String _demoUserId = 'demo_user_001';

  late TabController _tabController;
  HealthData? _latestData;
  List<HealthData> _historyData = [];
  bool _isLoading = true;
  int _selectedDays = 7; // 默认展示 7 天数据

  @override
  void initState() {
    super.initState();
    _tabController = TabController(length: 4, vsync: this);
    _loadData();
  }

  /// 加载健康数据
  Future<void> _loadData() async {
    setState(() => _isLoading = true);

    // 监听最新数据
    _firebaseService.streamLatestHealthData(_demoUserId).listen((data) {
      if (mounted) {
        setState(() => _latestData = data);
      }
    });

    // 加载历史数据
    await _loadHistory();
  }

  /// 加载指定天数的历史数据
  Future<void> _loadHistory() async {
    try {
      final now = DateTime.now();
      final startDate = now.subtract(Duration(days: _selectedDays));
      final history = await _firebaseService.getHealthHistory(
        _demoUserId,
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
          SnackBar(content: Text('加载数据失败: $e')),
        );
      }
    }
  }

  @override
  void dispose() {
    _tabController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('健康数据'),
        bottom: TabBar(
          controller: _tabController,
          tabs: const [
            Tab(text: '心率', icon: Icon(Icons.favorite, size: 18)),
            Tab(text: '血氧', icon: Icon(Icons.air, size: 18)),
            Tab(text: '步数', icon: Icon(Icons.directions_walk, size: 18)),
            Tab(text: '睡眠', icon: Icon(Icons.bedtime, size: 18)),
          ],
        ),
      ),
      body: Column(
        children: [
          // 实时健康数据概览
          _buildCurrentDataBar(),
          // 时间范围选择
          _buildTimeRangeSelector(),
          // 图表区域
          Expanded(
            child: _isLoading
                ? const Center(child: CircularProgressIndicator())
                : TabBarView(
                    controller: _tabController,
                    children: [
                      _buildChartView(
                        dataExtractor: (d) => d.heartRate.toDouble(),
                        color: Colors.red,
                        label: '心率 (bpm)',
                        minY: 40,
                        maxY: 140,
                        normalMin: AppConfig.HEART_RATE_MIN.toDouble(),
                        normalMax: AppConfig.HEART_RATE_MAX.toDouble(),
                      ),
                      _buildChartView(
                        dataExtractor: (d) => d.spO2,
                        color: Colors.blue,
                        label: '血氧 (%)',
                        minY: 85,
                        maxY: 100,
                        normalMin: AppConfig.SPO2_MIN,
                        normalMax: 100,
                      ),
                      _buildChartView(
                        dataExtractor: (d) => d.steps.toDouble(),
                        color: Colors.green,
                        label: '步数',
                        minY: 0,
                        maxY: null, // 自动计算
                      ),
                      _buildChartView(
                        dataExtractor: (d) => d.sleepHours,
                        color: Colors.indigo,
                        label: '睡眠 (小时)',
                        minY: 0,
                        maxY: 12,
                      ),
                    ],
                  ),
          ),
        ],
      ),
    );
  }

  /// 顶部实时数据栏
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
              value: _latestData?.spO2.toStringAsFixed(1) ?? '--',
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

  /// 时间范围选择器
  Widget _buildTimeRangeSelector() {
    return Padding(
      padding: const EdgeInsets.symmetric(horizontal: 16),
      child: Row(
        children: [
          const Text('时间范围:', style: TextStyle(fontWeight: FontWeight.w500)),
          const SizedBox(width: 8),
          ...[1, 7, 30].map((days) {
            final label = days == 1 ? '今日' : '$days天';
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

  /// 构建图表视图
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
            Text('暂无数据', style: TextStyle(color: Colors.grey, fontSize: 16)),
          ],
        ),
      );
    }

    // 提取数据点
    final spots = <FlSpot>[];
    for (var i = 0; i < _historyData.length; i++) {
      spots.add(FlSpot(i.toDouble(), dataExtractor(_historyData[i])));
    }

    // 自动计算 maxY
    final calculatedMaxY = maxY ??
        (spots.map((s) => s.y).reduce((a, b) => a > b ? a : b) * 1.2);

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
                gridData: FlGridData(
                  show: true,
                  drawVerticalLine: false,
                  horizontalInterval: (calculatedMaxY - minY) / 5,
                  getDrawingHorizontalLine: (value) {
                    // 在正常范围边界绘制参考线
                    if ((normalMin != null &&
                            (value - normalMin).abs() < 1) ||
                        (normalMax != null &&
                            (value - normalMax).abs() < 1)) {
                      return FlLine(
                        color: Colors.orange.withOpacity(0.5),
                        strokeWidth: 1,
                        dashArray: [5, 5],
                      );
                    }
                    return FlLine(
                      color: Colors.grey.withOpacity(0.15),
                      strokeWidth: 1,
                    );
                  },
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
                              DateFormat('MM/dd').format(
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
                          '$time\n${spot.y.toStringAsFixed(1)}',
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
