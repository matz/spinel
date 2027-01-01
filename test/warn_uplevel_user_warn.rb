# A program-defined warn method with an uplevel: keyword is an ordinary
# call. Only calls that resolve to builtin Kernel#warn are uplevel sites,
# whether the call is written with a receiver, constant receiver or bare.
class Reporter
  def initialize(name) = @name = name
  def warn(message, uplevel:) = puts("#{@name}: #{message} (level #{uplevel})")
  def run(level) = warn("instance", uplevel: level)
  def in_lambda(level) = -> { warn("lambda", uplevel: level) }.call
end

class List
  def self.warn(message, uplevel:) = puts("class: #{message} (level #{uplevel})")
  def self.run(level) = warn("class bare", uplevel: level)
end

module Warnings
  def warn(message, uplevel:) = puts("module: #{message} (level #{uplevel})")
end

class IncludesWarnings
  include Warnings
  def go(level) = warn("mixed", uplevel: level)
end

level = 1
reporter = Reporter.new("reporter")
reporter.warn("ok", uplevel: level)
reporter.run(level)
reporter.in_lambda(2)
List.warn("const", uplevel: level)
List.run(3)
IncludesWarnings.new.go(level)
