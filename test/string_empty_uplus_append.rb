["".freeze, "".b.freeze].each do |source|
  [16, 37, 38, 39, 53, 54, 55, 1024].each do |n|
    line = +source
    copy = +line
    line << ("x" * n)
    GC.start
    copy << "\0"
    p line == ("x" * n + "\0"), line.encoding.name, line.ascii_only?
  end
  p source.empty?, source.frozen?
end
