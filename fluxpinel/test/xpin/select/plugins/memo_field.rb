# The interpreter runs this file; bin/memo.rb loads it with its name.
Request.run("/a") do
  # a variable of the compiled class is a field of a C type
  begin
    @status = 404
  rescue NotImplementedError => e
    puts e.message
  end
  p status
end
