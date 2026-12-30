# Copyright (c) 2026 Lily (liwybloc)
#
# Licensed for personal, non-commercial use only. Commercial use, redistribution, sublicensing, sale, rental, lease,
# or inclusion in a paid product or service is prohibited without prior
# written permission from the copyright holder.
#
# See the LICENSE file in the project root for the full license terms.
#
# License-Identifier: LicenseRef-Lily-Personal-NonCommercial-2026

from typing import Any, Awaitable, Callable, Protocol


class SonicWSAdapter(Protocol):
    """Cross-process room membership and broadcast contract."""

    def start(
        self, server_id: str, receiver: Callable[[dict[str, Any]], Awaitable[None]]
    ): ...
    def publish(self, message: dict[str, Any]): ...
    def join(self, connection_id: int, room: str): ...
    def leave(self, connection_id: int, room: str): ...
    def disconnect(self, connection_id: int): ...
    def close(self): ...
