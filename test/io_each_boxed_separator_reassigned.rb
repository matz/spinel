require "stringio"
require "tempfile"
# The separator is read as the walk starts, and the block assigns another.
Tempfile.create("sep") do |f|
  f.write((1..200).map { |i| "l#{i}" }.join("--"))
  f.flush
  keep = $/
  [File.open(f.path), [1, 2]].each do |src|
    $/ = "-" * 2 if src.is_a?(File)
    n = 0
    last = nil
    blk = proc { |l|
      n += 1
      last = l
      $/ = "+" * (n % 7 + 2)
      40.times { |k| "x" * k + n.to_s }
      GC.start if n % 5 == 0
    }
    src.each(&blk)
    p n
    p last
  end
  $/ = keep
end
