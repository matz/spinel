module Tags
  def self.each_with_index
    yield :a, 0
    :own
  end
end

def run_brk(x, stop)
  x.each_with_index { |v, i| break :stopped if stop }
end

def run_plain(x)
  x.each_with_index { |v, i| v }
end

p run_plain(Tags)
p run_brk(Tags, false)
p run_brk(Tags, true)
p run_brk([1], false)
p run_brk([1], true)
