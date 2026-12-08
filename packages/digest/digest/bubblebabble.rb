# Spinel bundled `digest/bubblebabble`: the Bubble Babble encoding CRuby's
# ext/digest/bubblebabble adds, as Digest.bubblebabble plus the
# Digest::Instance and Digest::Class spellings over a digest's bytes.
require "digest"

module Digest
  BUBBLEBABBLE_VOWELS = "aeiouy"
  BUBBLEBABBLE_CONSONANTS = "bcdfghklmnprstvzx"

  # Five letters for each pair of bytes, a dash between pairs, an "x" at
  # both ends; a running seed mixes the pairs into the vowels.
  def self.bubblebabble(string)
    bytes = string_bytes(string).bytes
    vowels = BUBBLEBABBLE_VOWELS
    cons = BUBBLEBABBLE_CONSONANTS
    seed = 1
    rounds = bytes.size / 2 + 1
    out = +"x"
    i = 0
    while i < rounds
      if i + 1 < rounds || bytes.size.odd?
        byte1 = bytes[2 * i]
        out << vowels[(((byte1 >> 6) & 3) + seed) % 6]
        out << cons[(byte1 >> 2) & 15]
        out << vowels[((byte1 & 3) + seed / 6) % 6]
        if i + 1 < rounds
          byte2 = bytes[2 * i + 1]
          out << cons[(byte2 >> 4) & 15]
          out << "-"
          out << cons[byte2 & 15]
          seed = (seed * 5 + byte1 * 7 + byte2) % 36
        end
      else
        out << vowels[seed % 6]
        out << cons[16]
        out << vowels[seed / 6]
      end
      i += 1
    end
    out << "x"
    out
  end

  module Instance
    def bubblebabble = Digest.bubblebabble(digest)
  end

  class Class
    def self.bubblebabble(string, *args) = Digest.bubblebabble(digest(string, *args))
  end
end
