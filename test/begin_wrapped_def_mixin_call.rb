# include or prepend in an instance method raises NoMethodError when the
# method runs, also where the def is in a begin or an if of the class body.
module Greet; end
class Host
  begin
    def go
      include Greet
      :after
    end
  end
  begin
    private def hidden
      include Greet
      :hid
    end
  end
  if true
    def run
      prepend Greet
      :ran
    end
  end
  begin
    def safe = :safe
  rescue
    nil
  end
  def call_hidden = hidden
end
[:go, :call_hidden, :run, :safe].each do |m|
  begin
    p Host.new.send(m)
  rescue NoMethodError => e
    p e.name
  end
end
p Host.include?(Greet)
