"""Generate the compact tables and neural evaluators embedded in ur_ai.

Download finkel.rgu and masters3d.rgu from
https://huggingface.co/sothatsit/RoyalUrModels/tree/main outside the repository.
From the project root, run each once with Python 3.10+, NumPy and PyTorch.

    python3 tools/train_ai.py /path/to/finkel.rgu
    python3 tools/train_ai.py /path/to/masters3d.rgu

--tables-only needs just NumPy. The shipped models used NumPy 2.2.6 and
PyTorch 2.9.1 with CUDA. Training also works on CPU. GPU results may vary.
Each .end contains little-endian 16-bit values in the order below. Each
.net contains float32 biases followed by input-major weights for each layer.
Neither the original maps nor the training environment are needed to play.
"""
import argparse
import json
from pathlib import Path

import numpy as np


class Solution:
    """Read RoyalUr's RGU v0 format. Positions are relative to the next roller."""

    def __init__(self, path):
        with path.open("rb") as stream:
            if stream.read(4) != b"RGU\0":
                raise ValueError("Expected RGU v0")
            metadata = json.loads(stream.read(int.from_bytes(stream.read(4), "big")))
            settings = metadata["game_settings"]
            self.masters = settings["paths"] == "masters"
            self.length = 16 if self.masters else 14
            expected = ("masters", "three_binary_0eq4") if self.masters else ("Bell", "FourBinary")
            if ((settings["paths"], settings["dice"]) != expected
                    or settings["start_pieces"] != 7 or settings["safe_rosettes"] == self.masters
                    or not settings["rosettes_grant_rolls"] or settings["captures_grant_rolls"]):
                raise ValueError("Incompatible rules")
            count = int.from_bytes(stream.read(4), "big")
            sizes = np.fromfile(stream, ">u4", count).tolist()
            total = sum(sizes)
            if stream.tell() + total * 6 != path.stat().st_size:
                raise ValueError("Expected complete 16-bit solution")
            self.keys = np.fromfile(stream, ">u4", total).astype(np.uint32, copy=False)
            self.values = np.fromfile(stream, ">u2", total)
            self.offsets = np.cumsum([0] + sizes)

        # Each shared square is a ternary digit (empty, opponent, roller).
        # Masters splits the digits into two six-square groups in physical order.
        masks = np.arange(1 << self.length, dtype=np.int64)
        self.population = np.array([i.bit_count() for i in range(len(masks))])
        self.lanes = []
        self.shared = []
        for player in (0, 1):
            private = [4, 3, 2, 1]
            if self.masters:
                loop = [16, 11, 12, 15, 14, 13] if player == 0 else [12, 11, 16, 13, 14, 15]
                common = [5, 6, 7, 8, 9, 10] + loop
            else:
                private.extend([14, 13])
                common = list(range(5, 13))
            lane = sum(((masks >> (s - 1)) & 1) << i for i, s in enumerate(private))
            shift = 24 if self.masters else 19
            self.lanes.append(lane << shift if player == 0 else lane)
            digits = [(masks >> (s - 1)) & 1 for s in common]
            self.shared.append(sum(d << i for i, d in enumerate(digits)))
            segment = 6 if self.masters else 8
            for start in range(0, len(common), segment):
                value = sum(d * 3 ** (segment - i - 1)
                            for i, d in enumerate(digits[start:start + segment]))
                shift = (14 if start == 0 else 4) if self.masters else 6
                self.lanes[player] += (2 - player) * (value << shift)

    def lookup(self, a, b, reserve_a, reserve_b):
        key = self.lanes[0][a] + self.lanes[1][b]
        if not self.masters:
            # Finkel omits the impossible eight dark pieces in the shared lane.
            key -= (((key >> 6) & 8191) > 3280) * 64
        key += (reserve_a * 8 + reserve_b) << (28 if self.masters else 25)
        if np.any((key >> 32) >= len(self.offsets) - 1):
            raise ValueError("Missing solution segment")
        indices = np.empty(len(key), dtype=np.int64)
        for group, (start, end) in enumerate(zip(self.offsets, self.offsets[1:])):
            select = (key >> 32) == group
            found = start + np.searchsorted(self.keys[start:end], key[select].astype(np.uint32))
            if np.any(found >= end):
                raise ValueError("Position outside solution segment")
            indices[select] = found
        if not np.array_equal(self.keys[indices], key.astype(np.uint32)):
            raise ValueError("Position missing in solution")
        return self.values[indices]

    def endgames(self, output):
        # Same ordering as Endgames in src/ai. Keep zero padding for overlaps,
        # so lookup needs only two mask ranks and a multiply-add.
        order = np.argsort(self.population, kind="stable")
        with output.open("wb") as stream:
            for us in range(1, 5):
                for them in range(1, 6 - us):
                    a, b = np.meshgrid(order[self.population[order] <= us],
                                       order[self.population[order] <= them], indexing="ij")
                    valid = (self.shared[0][a] & self.shared[1][b]) == 0
                    result = np.zeros(a.shape, dtype="<u2")
                    a, b = a[valid], b[valid]
                    result[valid] = self.lookup(a, b, us - self.population[a], them - self.population[b])
                    result.tofile(stream)

    def examples(self, rng, n):
        # Vary the number of deployed counters independently of the score.
        # Uniform sampling of RGU keys would heavily favour crowded boards.
        a, b = [rng.integers(1 << self.length, size=n) for _ in range(2)]
        for side in (a, b):
            side &= np.where(rng.random(n) < .8, rng.integers(1 << self.length, size=n), -1)
        valid = ((self.shared[0][a] & self.shared[1][b]) == 0)
        valid &= (self.population[a] <= 7) & (self.population[b] <= 7)
        a, b = a[valid], b[valid]
        counts = [self.population[a], self.population[b]]
        remaining = [rng.integers(np.maximum(c, 1), 8) for c in counts]
        keep = remaining[0] + remaining[1] > 5
        reserves = [r - c for r, c in zip(remaining, counts)]
        x = np.empty((len(a), 40), dtype=np.float32)
        for i, board in enumerate((a, b)):
            side = x[:, 20*i:20*i+20]
            side[:, :16] = (board[:, None] >> np.arange(16)) & 1
            side[:, 16] = reserves[i] / 7
            side[:, 17] = remaining[i] / 7
            side[:, 18] = reserves[i] == 0
            side[:, 19] = remaining[i] == 1
        y = self.lookup(a[keep], b[keep], reserves[0][keep], reserves[1][keep])
        return x[keep], y.astype(np.float32) / 65535


def train(solution, output):
    import torch
    from torch import nn

    rng = np.random.default_rng(541)
    torch.manual_seed(541)
    device = "cuda" if torch.cuda.is_available() else "cpu"
    torch.set_num_threads(4)
    data = [solution.examples(rng, 500_000) for _ in range(24)]
    x, y = [torch.from_numpy(np.concatenate(parts)).to(device) for parts in zip(*data)]
    del data
    print(device, len(y), "examples")
    model = nn.Sequential(nn.Linear(40, 64), nn.ReLU(), nn.Linear(64, 32),
                          nn.ReLU(), nn.Linear(32, 1), nn.Sigmoid()).to(device)
    optimizer = torch.optim.Adam(model.parameters(), lr=.004)
    schedule = torch.optim.lr_scheduler.CosineAnnealingLR(optimizer, 40, eta_min=.0001)
    for epoch in range(40):
        for indices in (torch.randperm(len(y) - 50000, device=device) + 50000).split(4096):
            optimizer.zero_grad(set_to_none=True)
            loss = (model(x[indices]).flatten() - y[indices]).square().mean()
            loss.backward()
            optimizer.step()
        schedule.step()
        with torch.no_grad():
            error = (model(x[:50000]).flatten() - y[:50000]).abs().mean().item()
            print(epoch + 1, "validation MAE", error)
    with output.open("wb") as stream:
        for layer in model:
            if isinstance(layer, nn.Linear):
                for tensor in (layer.bias, layer.weight.T):
                    tensor.detach().cpu().numpy().astype("<f4").tofile(stream)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("solution", type=Path)
    parser.add_argument("--tables-only", action="store_true")
    args = parser.parse_args()
    solution = Solution(args.solution)
    name = "masters" if solution.masters else "finkel"
    base = Path("assets/ai") / name
    solution.endgames(base.with_suffix(".end"))
    if not args.tables_only:
        train(solution, base.with_suffix(".net"))
