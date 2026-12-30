module Clock
  class Time
    def self.at(n) = n + 40
  end
  def self.install
    Time.class_eval do
      def self.build(n) = at(n)
    end
    ::Time.class_eval do
      def self.make(n) = at(n)
    end
  end
end
Clock.install
p Clock::Time.build(2), ::Time.make(7).to_i
