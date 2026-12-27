# did_you_mean.rb -- DidYouMean::Correctable, for an error class of a
# program whose corrections go in its detailed_message.
#
# The package has the spell checker and the formatter alone. CRuby also
# includes this module in NameError and KeyError, which Fluxpinel does not.
module DidYouMean
  module Correctable
    def original_message
      to_s
    end

    def detailed_message(highlight: true, did_you_mean: true, **)
      msg = super.dup
      return msg unless did_you_mean
      suggestion = DidYouMean::Formatter.message_for(corrections)
      suggestion = suggestion.gsub(/.+/) { "\e[1m" + $& + "\e[m" } if highlight
      msg << suggestion
    rescue
      super
    end
  end
end
