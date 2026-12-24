class H
  @@h = 1
  def self.set = (@@h ||= 5)
  def self.get = @@h
end
H.freeze
begin
  H.set
  puts "no raise"
rescue => e
  puts e.class
end
p H.get
