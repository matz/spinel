# An operator on what a class method that only raises gives, the receiver a
# class value (`self.class.cols + self.class.names`): the call is typed as no
# value, and the program was refused as "unsupported arithmetic". It is run for
# its raise. The argument is not evaluated, as CRuby never reaches it.
module Rec
  class Base
    def self.cols
      raise NotImplementedError, "#{name}.cols must be overridden"
    end

    def self.names
      puts "names"
      []
    end

    def self.count
      raise NotImplementedError, "#{name}.count"
    end

    def list
      only = self.class.cols + self.class.names
      only
    end

    def rest
      self.class.cols - self.class.names
    end

    def twice
      self.class.cols * 2
    end

    def less
      n = self.class.count - 1
      "less #{n}"
    end

    def share
      self.class.count / 2 + self.class.count % 3
    end

    def power
      self.class.count**2
    end

    def text
      self.class.count + "x"
    end

    def list_or_empty
      self.class.cols + self.class.names
    rescue NotImplementedError
      ["rescued"]
    end
  end
end

class App < Rec::Base
end

def tries(what)
  puts "#{what}: #{yield.inspect}"
rescue NotImplementedError => e
  puts "#{what}: #{e.message}"
end

app = App.new
tries("list") { app.list }
tries("rest") { app.rest }
tries("twice") { app.twice }
tries("less") { app.less }
tries("share") { app.share }
tries("power") { app.power }
tries("text") { app.text }
tries("rescued") { app.list_or_empty }
