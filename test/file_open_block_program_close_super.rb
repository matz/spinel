# A File.open block in a program with its own File#close that calls super still runs and returns the block's value.
require "tmpdir"

TMP_PATH = File.join(Dir.tmpdir, "file_open_block_program_close_super.#{Process.pid}.tmp")
File.write(TMP_PATH, "abc")

class File
  def close
    super
  end
end

p File.open(TMP_PATH) { |f| 7 }
p File.open(TMP_PATH) { |f| f.read }
File.delete(TMP_PATH)
