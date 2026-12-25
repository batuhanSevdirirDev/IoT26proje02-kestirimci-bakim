#include "calibration_math.h"

#include <math.h>

#include "rounding.h"

void meanAndStandardDeviation(const double* values, size_t count, double& mean,
                              double& standardDeviation) {
  mean = 0.0;
  standardDeviation = 0.0;
  if (count == 0) return;

  double sum = 0.0;
  for (size_t i = 0; i < count; i++) sum += values[i];
  mean = sum / static_cast<double>(count);

  // Farklar ortalama bulunduktan sonra ikinci bir geçişte toplanır. Kareler toplamından
  // ortalamanın karesini çıkaran tek geçişli hesaba göre yuvarlama hatası daha küçüktür.
  double sumOfSquaredDifferences = 0.0;
  for (size_t i = 0; i < count; i++) {
    double difference = values[i] - mean;
    sumOfSquaredDifferences += difference * difference;
  }
  standardDeviation = sqrt(sumOfSquaredDifferences / static_cast<double>(count));
}

double effectiveMinimumMargin(const MinimumMargin& margin, double mean) {
  return fmax(margin.absolute, margin.ratioOfMean * fabs(mean));
}

ChannelCalibration calibrateChannel(const double* values, size_t count, double sigmaMultiplier,
                                    const MinimumMargin& minimumMargin,
                                    const CalibrationRounding& rounding) {
  double mean = 0.0;
  double standardDeviation = 0.0;
  meanAndStandardDeviation(values, count, mean, standardDeviation);

  double threshold = mean + sigmaMultiplier * standardDeviation;
  double margin = effectiveMinimumMargin(minimumMargin, mean);
  if (threshold < mean + margin) threshold = mean + margin;

  ChannelCalibration result;
  result.mean = roundToDecimals(mean, rounding.meanDecimals);
  result.standardDeviation = roundToDecimals(standardDeviation, rounding.standardDeviationDecimals);
  result.threshold = roundToDecimals(threshold, rounding.thresholdDecimals);
  return result;
}
