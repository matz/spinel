class Café
  def greeting
    "hello"
  end
end

begin
  p Café.new.greeting
rescue StandardError
  p :failed
end

begin
  Café.new.greeting
  raise "raised"
rescue RuntimeError => error
  p error.message
end
