# A subclass's override of a yielding top-level def, under a condition only the
# run decides: where the branch did not run, a call with a block from the
# superclass runs the top-level def.
def tick
  yield 1
  [1]
end

class A
  def go
    tick do |x|
      puts "#{self.class} #{x}"
      break if x > 5
    end
    :done
  end
end

class InIf < A
  if ARGV.size > 0
    def tick = yield(9)
  end
end

class Modifier < A
  (def tick = yield(9)) if ARGV.size > 0
end

class Reopened < A
end

if ARGV.size > 0
  class Reopened
    def tick = yield(9)
  end
end

class InCase < A
  case ARGV.size
  when 1 then def tick = yield(9)
  end
end

[A, InIf, Modifier, Reopened, InCase].each { |k| p k.new.go }
