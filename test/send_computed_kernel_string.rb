class Widget
  def check_gadget!(opts)
    opts[:force] ? "forced" : "plain"
  end

  def go(kind)
    send(kind.to_sym, force: true)
  end
end

w = Widget.new
p w.go(ARGV[0] || "check_gadget!")
p w.go(ARGV[1] || "String")
