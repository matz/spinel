require "logger"

p Logger::Severity.respond_to?(:coerce)
p Logger::Severity.constants.sort

# Integer severities pass through unchanged, including values outside 0..5.
[-1, 0, 1, 2, 3, 4, 5, 99].each do |n|
  p [n, Logger::Severity.coerce(n)]
end

# Symbol and String severities match case-insensitively.
[
  :debug, :info, :warn, :error, :fatal, :unknown, :WARN, :Error, :Unknown,
  "debug", "INFO", "Warn", "error", "FATAL", "unknown", "UnKnOwN"
].each do |v|
  p [v, Logger::Severity.coerce(v)]
end

# Constants on Logger and Logger::Severity.
p [
  Logger::Severity.coerce(Logger::DEBUG),
  Logger::Severity.coerce(Logger::Severity::WARN),
  Logger::Severity.coerce(Logger::UNKNOWN)
]

# Custom #to_s object and String subclass.
class CustomLevel
  def initialize(text)
    @text = text
  end

  def to_s
    @text
  end
end

class SubLevel < String
end

p [:custom_ok, Logger::Severity.coerce(CustomLevel.new("WARN"))]
p [:substr_ok, Logger::Severity.coerce(SubLevel.new("Error"))]

# Invalid severities raise ArgumentError with CRuby's message.
[nil, "", "any", :any, " warn ", "debug!", 2.0, true, false, CustomLevel.new("nope")].each do |v|
  label = v.is_a?(CustomLevel) ? "CustomLevel" : v
  begin
    Logger::Severity.coerce(v)
    p [:unexpected, label]
  rescue ArgumentError => e
    p [:err, label, e.class, e.message]
  end
end

# Logger.new(level:), #level=, #sev_threshold=, and #with_level delegate through Severity.coerce.
log = Logger.new(nil, level: :warn)
p log.level
log.level = "ERROR"
p log.level
log.sev_threshold = CustomLevel.new("fatal")
p log.level
p log.with_level(:debug) { log.level }
p log.level
begin
  log.level = :bogus
rescue ArgumentError => e
  p [:level_err, e.class, e.message]
end
