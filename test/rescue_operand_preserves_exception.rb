# The class expression can handle a second exception in the same slot.
# Both a match and a miss must keep the original object.
def rescue_operand(klass)
  original = RuntimeError.new("outer")
  begin
    raise original
  rescue (begin
            p $!.equal?(original)
            begin
              raise "marker"
            rescue => nested
              puts nested.message
            end
            klass
          end) => matched
    p matched.equal?(original)
    puts $!.message
  rescue => other
    p other.equal?(original)
    puts $!.message
  end
end

rescue_operand(RuntimeError)
rescue_operand(ArgumentError)

begin
  begin
    raise "propagated".dup
  rescue (begin
            begin
              raise "secondary"
            rescue
              puts "checking"
            end
            GC.start
            ArgumentError
          end)
    puts "unreachable"
  end
rescue => final
  puts final.message
end
p $!

# A bare raise in the class expression still names the inner exception.
begin
  raise ArgumentError, "outer"
rescue ArgumentError
  begin
    begin
      raise TypeError, "inner"
    rescue (begin; raise; StandardError; end)
      puts :unreachable
    end
  rescue TypeError => e
    puts :type, e.message
  rescue ArgumentError => e
    puts :argument, e.message
  end
  puts $!.message
end

# During unwinding the innermost ensure handles a different exception.
begin
  begin
    raise ArgumentError, "matching"
  rescue (begin
            begin
              raise TypeError, "from ensure"
            ensure
              raise
            end
            StandardError
          end)
    puts :unreachable
  end
rescue TypeError => e
  puts :type, e.message
rescue ArgumentError => e
  puts :argument, e.message
end
