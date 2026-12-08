# A removed class variable used as a String Hash key (in a literal or store)
# must be read before evaluating the value expression so NameError fires before
# any side effect in the value runs, and a Hash store must evaluate its
# receiver before a value expression that rebinds the receiver variable.

class RemovedCvarKey
  @@k = "hello".dup

  def self.run
    remove_class_variable(:@@k)

    ran = false
    begin
      _h = { @@k => (ran = true; "val") }
    rescue NameError
      puts "lit ran=#{ran}"
    end

    h = { "seed" => "v" }
    ran = false
    begin
      h[@@k] = (ran = true; "val")
    rescue NameError
      puts "aset ran=#{ran}"
    end

    ran = false
    begin
      h.store(@@k, (ran = true; "val"))
    rescue NameError
      puts "store ran=#{ran}"
    end

    orig = { "a" => 0 }
    other = { "a" => 0 }
    k = "b".dup
    cur = orig
    cur.store(k, (cur = other; 1))
    puts "rebind orig=#{orig["b"]} other=#{other["b"].inspect}"

    orig2 = { "a" => 0 }
    other2 = { "a" => 0 }
    cur2 = orig2
    res = (cur2[k] = (cur2 = other2; 2))
    puts "rebind_val res=#{res} orig2=#{orig2["b"]} other2=#{other2["b"].inspect}"
  end
end

RemovedCvarKey.run
