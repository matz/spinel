require_relative "cexit"
[3, 0].each do |status|
  begin
    CExit.leave(status)
  rescue SystemExit => e
    p [e.status, e.success?, e.message]
  ensure
    puts "cleanup"
  end
end
puts "continued"
