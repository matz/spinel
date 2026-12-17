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

  # the files of the gem, by a listing of its own directory
  def self.files
    found = Dir[File.join(DIR, "*.rb")].map { |f| File.basename(f) }
    data = Dir.glob("../data/*", base: __dir__) == ["../data/words.txt"]
    dirs = Dir.glob(File.join(__dir__, "..", "*/")).map { |d| d.delete_prefix(__dir__) } == ["/../data/", "/../lib/"]
    data && dirs && Dir.exist?(DIR) && Dir.children(DIR).sort == found ? found : []
  end

  def self.report = [Alpha::NAME, Beta::NAME, Plaingem.twice(21), words, files]
end
