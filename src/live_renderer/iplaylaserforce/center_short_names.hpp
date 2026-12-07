/**
 * Short display names for iPlayLaserforce centers.
 *
 * Maps verbose center names returned by the iPlayLaserforce memberDetails API
 * to concise display names used by player_top_center_* placeholders.
 *
 * Usage example:
 *   std::string short_name = live_renderer::CenterShortNames::GetShortName(
 *       "The Fun Warehouse, Syracuse");  // "Syracuse"
 */

#ifndef LIVE_RENDERER_IPLAYLASERFORCE_CENTER_SHORT_NAMES_HPP_
#define LIVE_RENDERER_IPLAYLASERFORCE_CENTER_SHORT_NAMES_HPP_

#include <string>
#include <string_view>
#include <unordered_map>

namespace live_renderer {

/**
 * @brief Lookup table mapping full iPlayLaserforce center names to short names.
 */
class CenterShortNames {
public:
    /**
     * Returns the internal dictionary of full center names to short names.
     * @return Map of full center name -> short display name.
     */
    static const std::unordered_map<std::string, std::string>& GetMap();

    /**
     * Resolves the short display name for a center, falling back to the
     * original name (trimmed) if no mapping exists.
     * @param center_name Full center name from MemberDetails.
     * @return Mapped short name, or the original name if unmapped.
     */
    static std::string GetShortName(std::string_view center_name);
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_IPLAYLASERFORCE_CENTER_SHORT_NAMES_HPP_
