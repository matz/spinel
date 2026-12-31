# A program's own Hash#reject (Open3's popen2e calls it on the options)
# turns the check of unknown spawn keys off, so the command still runs.
require "open3"
class Hash
  def reject(&blk) = { tag: 1 }
end
Open3.popen2e("echo hi") { |i, o, t| p o.read; p t.value.success? }
