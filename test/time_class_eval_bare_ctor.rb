module Extras
  def self.add
    Time.class_eval do
      def self.build(h) = at(h["s"], h["n"])
    end
    ::Time.module_eval do
      def self.epoch = utc(1970, 1, 1)
    end
  end
end

Extras.add
t = Time.build({ "s" => 5, "n" => 7 })
p t.to_i, t.usec, Time.epoch.to_i
