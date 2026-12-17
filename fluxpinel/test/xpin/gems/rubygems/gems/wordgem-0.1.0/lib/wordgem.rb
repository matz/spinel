# A gem that spinel compiles, and that reads a data file beside lib.
module Wordgem
  def self.words
    File.read(File.join(__dir__, "../data/words.txt")).split
  end
end
