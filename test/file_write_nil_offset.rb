require "tmpdir"

def write_at(path, offset)
  File.write(path, "x", offset)
end

def maybe_offset(flag) = flag ? 1 : nil

Dir.mktmpdir do |dir|
  path = File.join(dir, "data")
  [1, nil].each do |offset|
    File.write(path, "abc")
    p write_at(path, offset)
    p File.read(path)
    File.write(path, "abc")
    p File.binwrite(path, "y", offset)
    p File.read(path)
    File.write(path, "abc")
    p File.write(path, "z", offset, encoding: "UTF-8")
    p File.read(path)
  end

  [true, false].each do |flag|
    File.write(path, "abc")
    p File.write(path, "x", maybe_offset(flag))
    p File.read(path)
  end

  [nil, false, "bad", 0].each do |offset|
    begin
      p write_at(path, offset)
    rescue TypeError => e
      p e.class
    end
  end
end
