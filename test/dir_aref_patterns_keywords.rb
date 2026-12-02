# Dir[pattern, pattern, base:, sort:]: several patterns beside the keywords,
# each globbed in order under them, the results concatenated.
require "tmpdir"
dir = File.join(Dir.tmpdir, "sp_dir_aref_keywords_#{Process.pid}")
Dir.mkdir(dir)
begin
  %w[visible b.txt a a-b].each { |f| File.write(File.join(dir, f), f) }
  pats = ["v*", "b*"]
  p Dir["v*", "b*", base: dir]
  p Dir[*pats, base: dir]
  p Dir["v*", "b*", sort: false, base: dir].sort
  p Dir["v*", "a*", base: dir, sort: true]
  Dir.chdir(dir) do
    p Dir["v*", "b*", base: nil]
    p Dir["v*", "b*", sort: true]
  end
  begin
    Dir["v*", "b*", base: dir, sort: 3]
  rescue ArgumentError => e
    p e.message
  end
ensure
  %w[visible b.txt a a-b].each { |f| File.delete(File.join(dir, f)) }
  Dir.rmdir(dir)
end
