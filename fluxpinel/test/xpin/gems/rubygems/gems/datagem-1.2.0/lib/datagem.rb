require "plaingem"

# A gem that loads a file by a path that it makes when it runs, and that
# reads a data file beside lib.
module Datagem
  DIR = File.expand_path("datagem/parts", __dir__)
  %w[Alpha Beta].each { |name| autoload name, File.join(DIR, name.downcase) }

  def self.words
    path = File.expand_path("../data/words.txt", __dir__)
    flags = File.open(path, File::RDONLY) { |f| f.read.split }
    File.open(path, "r") { |f| f.read.split == flags ? flags : [] }
  end

  def self.report = [Alpha::NAME, Beta::NAME, Plaingem.twice(21), words]
end
