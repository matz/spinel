# A method inlined at its call site whose Proc parameter (or local) a
# thread's block captures and a later block writes: the write goes to the
# inlined method's own cell
def rc(flipper)
  t = Thread.new { flipper.call }
  p t.value
  2.times { |i| flipper = i == 0 ? flipper.itself : -> { 7 }; yield }
  p flipper.call
end
rc(-> { 1 }) { }

def run_in_thread(label)
  w = Thread.new do
    begin
      Thread.handle_interrupt(Object => :never) do
        t = Thread.new do
        end
        label = label.tap { }; r = yield t
        [label, r]
      end
    end
  end
  w.value
end
p run_in_thread("thread join limit") { |t| t = t; t.join(30).equal?(t) }
