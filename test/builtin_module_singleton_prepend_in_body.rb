# A builtin module's singleton class takes a mixin from the body of another
# module or class, as the body runs (minitest's error_on_warning.rb:
# `::Warning.singleton_class.prepend ErrorOnWarning` inside `module Minitest`).
module Strict
  module ErrorOnWarning
    def warn(message, category: nil)
      raise ArgumentError, message
    end
  end

  ::Warning.singleton_class.prepend ErrorOnWarning
end

class Doubler
  module MathExt
    def twice(x) = x * 2
  end

  Math.singleton_class.prepend MathExt
end

begin
  Warning.warn("boom")
rescue ArgumentError => e
  puts "raised: #{e.message}"
end
p Math.twice(21)
p Math.sqrt(16)
