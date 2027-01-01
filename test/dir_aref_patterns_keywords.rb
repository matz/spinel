# Dir[pattern, pattern, base:, sort:]: several patterns beside the keywords,
# each globbed in order under them, the results concatenated.
require "tmpdir"

class GlobPattern
  VISIBLE = "v*"
  def to_path = "b*".dup
end

class BadGlobPattern
  def to_path = "a\0"
end

class GlobBase
  def to_path
    p :converted
    "."
  end
end

dir = File.join(Dir.tmpdir, "sp_dir_aref_keywords_#{Process.pid}")
Dir.mkdir(dir)
begin
  %w[visible b.txt a a-b].each { |f| File.write(File.join(dir, f), f) }
  pats = ["v*", "b*"]
  opts = { base: dir, sort: true }
  p Dir[**opts]
  p Dir["v*", "b*", **opts]
  p Dir["v*", **opts, sort: false]
  begin
    p Dir[**{sort: 3}]
  rescue ArgumentError => e
    p e.message
  end
  begin
    p Dir[**{flags: 0}]
  rescue ArgumentError => e
    p e.message
  end
  p Dir["v*", "b*", base: dir]
  p Dir[*pats, base: dir]
  p Dir["v*", "b*", sort: false, base: dir].sort
  p Dir["v*", "a*", base: dir, sort: true]
  Dir.chdir(dir) do
    # Dir[] takes any number of patterns, even without keywords.
    p Dir[]
    p Dir[base: "."]
    p Dir[sort: false]
    p Dir[sort: (p true), base: (p ".")]
    begin
      p Dir[sort: 3, base: GlobBase.new]
    rescue ArgumentError => e
      p e.message
    end
    p Dir[base: GlobBase.new]
    begin
      p Dir[base: "\0"]
    rescue ArgumentError => e
      p e.message
    end
    begin
      p Dir["v*", base: "\0"]
    rescue ArgumentError => e
      p e.message
    end
    begin
      p Dir[base: 1]
    rescue TypeError => e
      p e.message
    end
    p Dir["v*", "b*", "v*"]
    p Dir["b*", "a", "v*", "a"]
    p Dir["v*", "a", GlobPattern.new]
    begin
      p Dir["a\0"]
    rescue ArgumentError => e
      p e.message
    end
    begin
      p Dir["a", BadGlobPattern.new, "v*"]
    rescue ArgumentError => e
      p e.message
    end
    begin
      p Dir[BadGlobPattern.new, base: "."]
    rescue ArgumentError => e
      p e.message
    end
    p Dir["a", GlobPattern::VISIBLE]
    p Dir["a", "b*", GlobPattern::VISIBLE]
    begin
      p Dir["a", File::FNM_DOTMATCH]
    rescue TypeError => e
      p e.message
    end
    begin
      p Dir["v*", "a", nil]
    rescue TypeError => e
      p e.message
    end
    p Dir["v*", "b*", "v*", base: ".", sort: false]
    p Dir["v*", "b*", base: nil]
    p Dir["v*", "b*", sort: true]
  end
  begin
    Dir["v*", "b*", base: dir, sort: 3]
  rescue ArgumentError => e
    p e.message
  end
  # Dir.glob's second argument is its flags, with a block or without
  begin
    Dir.glob("v*", "b*", "v*")
  rescue ArgumentError => e
    p e.message
  end
  begin
    Dir.glob("v*", "b*", base: dir) { |f| p f }
  rescue TypeError => e
    p e.class
  end
  begin
    Dir.glob("v*", "b*", base: dir)
  rescue TypeError => e
    p e.class
  end
  r = []
  Dir.glob(["v*", "b*"], 0, base: dir) { |f| r << f }
  p r
  Dir.chdir(dir) do
    r = []
    Dir.glob(["v*", "b*"], 0) { |f| r << f }
    p r
  end
ensure
  %w[visible b.txt a a-b].each { |f| File.delete(File.join(dir, f)) }
  Dir.rmdir(dir)
end
