# Regression coverage for ibx_never_nil (bit-op nil-sensitivity analysis) and
# ssv_value (standard stream writer class bounding across tuple and ||= writes).

MASK_A = 1
MASK_B = MASK_A | 2

class BitHolder
  def initialize
    @mask = 0
    @mask |= 4
  end

  def combined(keys, key)
    m = 1
    m |= MASK_B
    n = m | @mask
    [n, keys.index(key) | 1]
  end
end

bh = BitHolder.new
p bh.combined(["a", "b"], "b")
p bh.combined(["a", "b"], "z")

class MiniBuf
  def initialize
    @buf = []
  end

  def write(s)
    @buf << s.to_s
    s.to_s.bytesize
  end

  def contents
    @buf.join
  end
end

class OrBuf
  def initialize
    @buf = []
  end

  def write(s)
    @buf << "or:" + s.to_s
    s.to_s.bytesize
  end

  def contents
    @buf.join
  end
end

def capture_via_tuple
  old_err = $stderr
  out, err = MiniBuf.new, MiniBuf.new
  chosen = true ? err : out
  $stderr = chosen
  warn "hello_tuple"
  $stderr = old_err
  err.contents
end

def capture_via_or_write(flag)
  old_err = $stderr
  w = nil
  w ||= OrBuf.new
  $stderr = flag ? w : old_err
  warn "hello_or"
  $stderr = old_err
  w.contents
end

p capture_via_tuple
p capture_via_or_write(true)

# File.open with a block returns the block's result, not an IO handle.
class BlkBuf
  def initialize
    @buf = []
  end

  def write(s)
    @buf << "blk:" + s.to_s
    s.to_s.bytesize
  end

  def contents
    @buf.join
  end
end

def capture_via_file_open_block
  old_err = $stderr
  blk_writer = BlkBuf.new
  $stderr = File.open(File::NULL) { blk_writer }
  warn "hello_blk"
  $stderr = old_err
  blk_writer.contents
end

p capture_via_file_open_block
