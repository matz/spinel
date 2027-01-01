require_relative "streamcheck"
def check(fd, opened)
  p StreamCheck.check(fd, opened)
rescue IOError => e
  p e.message
end

check(nil, false)
check(-1, false)
check(-1, true)
check(0, true)
check(1, true)
