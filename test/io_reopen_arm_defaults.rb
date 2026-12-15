# spinel: gc-stress
class Probe
  def self.mark(i)
    p i
    [i]
  end
end

class IO
  def info(a = Probe.mark(:io), b = a.first)
    b
  end
end

class File
  def info(a = Probe.mark(:file), b = a.first)
    b
  end
end

f = File.open(__FILE__)
p f.info
p $stdout.info
f.close
