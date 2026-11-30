# Warning.categories returns the category Symbols, also through ::Warning
# inside a module (minitest's -W<category> option).
p Warning.categories
module M
  def self.enable(s)
    if ::Warning.categories.include?(s.to_sym)
      ::Warning[s.to_sym] = true
    else
      puts "Known categories: %s" % [::Warning.categories.join(", ")]
    end
  end
end
M.enable("deprecated")
p Warning[:deprecated]
M.enable("nope")
p Warning.categories.size
