# Threads make and remove Tempfiles at once.
require "tempfile"
ths = 8.times.map do
  Thread.new do
    kept = nil
    30.times do
      kept = Tempfile.new("sp")
      kept.close
      kept.unlink
    end
    kept.path
  end
end
p ths.map(&:value)
