begin
  raise "outer"
rescue
  f = -> { raise }
  begin
    f.call
  rescue => e
    p e.message
  end
  begin
    Fiber.new { raise }.resume
  rescue => e
    p e.message
  end
end

begin
  f.call
rescue => e
  p e.message
end
