# map! { |s| s.to_s } over a boxed Array of Strings and Symbols. A round
# that read the receiver as the String array the block's value makes it
# typed the block parameter as a String, and :ddD was read as "".

class Array
  def extract!
    extracted = []
    reject! { |e| extracted << e if yield(e) }
    extracted
  end
end

def split_filters(filters)
  regexps, patterns = filters.partition { |f| f.is_a?(Regexp) }
  patterns.map!(&:to_s)
  deep = regexps.extract! { |r| r.source.include?("\\.") }
  [regexps, patterns, deep]
end

p split_filters([/A.a/, "ccC", :ddD, /b\.B/])

def names(list)
  regexps, words = list.partition { |f| f.is_a?(Regexp) }
  words.collect! { |w| w.to_s.upcase }
  regexps.extract! { |r| r.casefold? }
  words
end

p names([/x/i, :ab, "cd", :ef])
