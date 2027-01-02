# The interpreter runs this file; bin/memo.rb loads it with its name.
Request.run("/a") do
  # a variable of the compiled class is a field of a C type: the write
  # goes to the field, and the compiled method reads it
  @status = 404
  p status
  @path = "/b"
  puts path
end
