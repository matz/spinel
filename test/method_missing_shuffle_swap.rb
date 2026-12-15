
module Minitest
  def self.shuffle(list, seed)
    out = list.dup
    i = out.size - 1
    while i > 0
      j = seed % (i + 1)
      out[i], out[j] = out[j], out[i]
      i -= 1
    end
    out
  end

  class Runnable
    def self.methods_matching(re)
      public_instance_methods(true).grep(re).map(&:to_s)
    end

    def never = reporter.record(klass.new(method_name).run)
  end
end

module Minitest
  class Test < Runnable
    def test_a = 1
    def test_b = 2

    methods = methods_matching(/^test_/)
    case :random
    when :random, :parallel
      p Minitest.shuffle(methods.sort, 0)
    end
  end
end

class MySlate
  def self.included(base)
  end

  def method_missing(sym, ...)
    super
  end
end

class AroundPerson < MySlate
  def test_tidy_call_stack
    call_stack = exception.backtrace_locations
  end
end
