[(+__FILE__).force_encoding("US-ASCII"), __FILE__.b, +__FILE__].each do |path|
  File.open(path) do |file|
    path.replace("changed")
    copy = file.path
    p copy.encoding.name
    copy.replace("other")
    p [file.path == __FILE__, file.path.encoding.name]
  end
end
