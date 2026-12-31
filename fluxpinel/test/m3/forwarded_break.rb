def by_proc(&) = [proc(&).call]
def by_new(&) = [Proc.new(&).call]
def by_hash(&) = [Hash.new(&)[1]]
def by_dots(...) = proc(...)
def relay(&) = [by_dots(&).call]

[:by_proc, :by_new, :by_hash, :relay].each do |name|
  p send(name) { break 5 }
  p send(name) { next 6 }
end

def later(&) = proc(&)
[later { break 1 }, proc { break 2 }, Hash.new { break 3 }.default_proc].each do |callback|
  begin
    callback.call
  rescue LocalJumpError => e
    p e.message
  end
end
# a break of a captured block in another fiber is raised where it is
def in_fiber(&) = [proc(&), Hash.new(&)].map do |held|
  Fiber.new do
    held.is_a?(Hash) ? held[1] : held.call
  rescue LocalJumpError => e
    e.message
  end.resume
end
p in_fiber { break 1 }
# a call that a raise left has no break to take
def save(&) = ($held = [proc(&), Hash.new(&)]; raise "failed")
def late
  $held.each do |held|
    held.is_a?(Hash) ? held[1] : held.call
  rescue LocalJumpError => e
    puts e.message
  end
end
begin; save { break 1 }; rescue RuntimeError; end
late
save { break 1 } rescue nil
late
begin
  begin; save { break 1 }; ensure; late; end
rescue RuntimeError => e
  puts e.message
end
