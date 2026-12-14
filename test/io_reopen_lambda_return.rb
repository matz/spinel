# spinel: gc-stress
class IO
  def probe
    yield 1
    7
  end
end

runner = -> { STDOUT.probe { return 42 }; 9 }
p [runner][0].call
p [runner][0].call

nested = -> { STDOUT.probe { STDOUT.probe { return :early }; 8 }; 9 }
p [nested][0].call

def run_nested
  inner = lambda do
    begin
      STDOUT.probe { return :inner }
    ensure
      p :ensure
    end
    :missed
  end
  p [inner][0].call
  :outer
end
p run_nested

escaped = -> { proc { return 17 } }
later = [escaped][0].call
begin
  p later.call
rescue LocalJumpError
  p :expired
end

held = nil
breaker = ->(&b) { held = proc { return 17 }; b.call; 0 }
p breaker.call { break 7 }
GC.start
begin
  p held.call
rescue LocalJumpError
  p :broken_expired
end
