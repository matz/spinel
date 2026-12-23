# spinel: gc-stress
# spinel: share
# An exception that passes a rescue with no clause for it, a modifier rescue
# or a loop is not raised again there: it keeps the cause of its raise. It
# lost an implicit one, and one raised with `cause: nil` took the exception
# being handled where it passed.
def show(tag)
  yield
rescue Exception => e
  puts "#{tag}: #{e.message} <- #{e.cause.inspect}"
end

def implicit
  raise "first"
rescue
  raise NotImplementedError, "second"
end

def none
  raise IOError, "alone", cause: nil
end

def handling
  raise "outer"
rescue
  yield
end

def clause
  yield
rescue ZeroDivisionError
  p :unreached
end

show("clause") { clause { clause { implicit } } }
show("clause, runtime raise") { clause { begin; raise "first"; rescue; Integer("z"); end } }
show("clause, from an ensure") { clause { begin; raise "first"; ensure; raise "second"; end } }
show("clause, object") { clause { begin; raise "first"; rescue; raise IOError.new("object"); end } }
show("clause, nil") { handling { clause { none } } }
show("modifier") { implicit rescue p(:unreached) }
show("modifier value") { p((implicit rescue :unreached)) }

# a StopIteration the operand's loop ends on leaves its own cause behind
def operand(cls)
  loop { begin; raise "operand"; rescue; raise StopIteration; end }
  cls
end
show("operand") { begin; implicit; rescue operand(ZeroDivisionError); end }
show("operand, nil") { handling { begin; none; rescue operand(ZeroDivisionError); end } }
begin
  none
rescue operand(IOError) => e
  p e.cause
end

# the later raise keeps the loop's handler, which StopIteration would end
def stop = raise(StopIteration)
show("loop") { loop { implicit; stop } }
def ensure_in_loop
  loop do
    begin
      raise "first"
    ensure
      none
    end
    stop
  end
end
show("loop, nil") { ensure_in_loop }
def loop_value
  x = loop { handling { none }; stop }
  p x
end
show("loop value, nil") { loop_value }

show("find, nil") { handling { Enumerator.new { |y| y << 1 }.find { |x| none } } }

# ...and the frame of its raise
begin
  loop { implicit; stop }
rescue NotImplementedError => e
  p e.backtrace[0][/:(\d+)/, 1]
end

at_exit { p $!.cause }
begin
  clause { implicit }
rescue IOError
end
