# The parser loads the matching helper for IO.pipe with a block or encodings.
# CRuby opens the pair, yields it as one Array, which `|r, w|` splats, closes
# each end it opened when the block ends any way (whatever the block put in
# the Array), and answers the block's value. A
# block argument that is nil when the call runs (`IO.pipe(&b)`) leaves the
# blockless form, which answers the pair.
class IO
  def self.__sp_pipe_encoded(ext = nil, int = nil, binmode: false, **)
    pair = IO.pipe
    r, w = pair
    keep = false
    begin
      if binmode
        r.binmode
        w.binmode
      end
      r.set_encoding(ext, int) if ext
      unless block_given?
        keep = true
        return pair
      end
      yield pair
    ensure
      unless keep
        begin
          r.close
        ensure
          w.close
        end
      end
    end
  end

  def self.__sp_pipe
    pair = IO.pipe
    return pair unless block_given?
    r, w = pair
    begin
      yield pair
    ensure
      begin
        r.close
      ensure
        w.close
      end
    end
  end
end
