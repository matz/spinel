# IO.pipe with a block: spliced by the parser for a program that calls IO.pipe
# with one, and reached through the analysis' rename (desugar_dir_surface).
# CRuby opens the pair, yields it as one Array, which `|r, w|` splats, closes
# each end it opened when the block ends any way (whatever the block put in
# the Array), and answers the block's value. A
# block argument that is nil when the call runs (`IO.pipe(&b)`) leaves the
# blockless form, which answers the pair.
class IO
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
