require_relative "decimal"

["1.5", "-2.5e3x", "0x1p4", ".5", "", "abc", "1e400", "1_0", "3.14159265358979323846",
 "nan", "inf", "-infinity", " +NaN", "-", "- 1", ".", "-.5", "\t+7e2 ", "1.2e-"].each do |text|
  p DecimalReader.parse(text)
end
