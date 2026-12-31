class Ghost
  def method_missing(name, *args, **kw, &block)
    GC.start
    [name, args, kw, block && block.call(args.first)]
  end
end

ghost = Ghost.new
p ghost.absent
p ghost.small("x".dup, 2, key: "value") { |x| x.upcase }
[3, 4, 7, 8, 40].each do |n|
  p ghost.many(*Array.new(n) { |i| "arg#{i}" })
end
