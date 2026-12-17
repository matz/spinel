# Module#constants lists the constants a class body writes under a
# condition, a case or a begin, where they ran.
class R
  A = 1
  if ARGV.empty?
    B = 2
  end
  begin
    C = 3
  ensure
    nil
  end
  if ARGV.size > 99
    D = 4
  else
    E = 5
  end
  unless ARGV.empty?
    F = 6
  end
  case ARGV.size
  when 0 then G = 7
  else H = 8
  end
  begin
    raise "x" if ARGV.empty?
    I = 9
  rescue
    J = 10
  end
  if ARGV.empty?
    class K; end
    module L; end
  end
  def m = 1
end
p R.constants.sort
p R.const_defined?(:B), R.const_defined?(:D), R.const_defined?(:I)
p R.constants(false).sort.size
